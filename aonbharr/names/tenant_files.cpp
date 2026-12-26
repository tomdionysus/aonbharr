//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_files.h"

#include <algorithm>
#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <cstdint>
#include <deque>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "aonbharr/names/tenant_claims.h"
#include "aonbharr/names/tenant_order.h"
#include "dannan/contract/thread_safety.h"
#include "dannan/contract/time_wait.h"
#include "dannan/identity/durable_file.h"

namespace aonbharr::names {

namespace {

namespace asio = boost::asio;
namespace storage = dannan::storage;
using dannan::net::Bytes;
using dannan::sched::WorkerPool;
using Outcome = TenantSaved::Outcome;

// A file taken up.
struct Left {
  std::string name;
  std::string tenant;
  Bytes bytes;  // what it held, and so what may be removed
  TenantOrder order;
};

// What a piece of disk work came to.
struct Looked {
  std::string failed;                // why, when it did not happen: the round is tried again
  std::string refused;               // why the file is not an order: it is left
  std::vector<std::string> names;    // of the directory
  std::shared_ptr<const Left> left;  // one file, none when it has gone
  bool replaced = false;             // the file holds something else now, and stays as it is
};

Looked list_names(storage::FileSystem& files, const storage::Path& directory) {
  Looked out;
  const auto listed = files.list(directory);
  if (listed.ok()) {
    for (const auto& entry : listed.value()) out.names.push_back(entry.name);
  } else if (listed.error().kind != storage::ErrorClass::absent) {
    out.failed = describe(listed.error());
  }
  return out;
}

// The file's bytes, or of one past `most` one byte more; none when it has gone, or for `failed`.
std::optional<Bytes> read_whole(storage::FileSystem& files, const storage::Path& path, std::size_t most, std::string& failed) {
  const auto fail = [&failed](const storage::Error& error) {
    if (error.kind != storage::ErrorClass::absent) failed = describe(error);
    return std::nullopt;
  };
  auto file = files.open(path, storage::OpenMode::reading());
  if (!file.ok()) return fail(file.error());
  Bytes bytes(most + 1);
  const auto got = file.value()->read_at(0, bytes);
  if (!got.ok()) return fail(got.error());
  bytes.resize(got.value());
  return bytes;
}

Looked read_left(storage::FileSystem& files, const storage::Path& path) {
  Looked out;
  Left left;
  left.name = path.filename().string();
  const bool changes = !changed_tenant(left.name).empty();
  left.tenant = changes ? std::string(changed_tenant(left.name)) : left.name;
  if (!is_tenant_id(left.tenant)) {
    out.refused = "its name is neither a tenant's nor a change's";
    return out;
  }
  const auto entry = files.stat(path);
  if (!entry.ok()) {
    if (entry.error().kind != storage::ErrorClass::absent) out.failed = describe(entry.error());
    return out;
  }
  if (entry.value().type != storage::EntryType::file) {
    out.refused = "it is not a file";
    return out;
  }
  auto bytes = read_whole(files, path, tenant_order_max_bytes, out.failed);
  if (!bytes) return out;
  left.bytes = std::move(*bytes);
  try {
    left.order = decode_tenant_order(left.bytes);
  } catch (const BadTenant& bad) {
    out.refused = bad.what();
    return out;
  }
  if (std::holds_alternative<TenantEdit>(left.order) != changes) {
    out.refused = changes ? "it is named as a change and is a tenant to add" : "it is named as a tenant to add and is a change";
    return out;
  }
  out.left = std::make_shared<const Left>(std::move(left));
  return out;
}

// Puts `begun` in the file's place, synced, only while it holds `bytes`.
Looked put_begun(storage::FileSystem& files, const storage::Path& path, const Bytes& bytes, const Left& begun) {
  Looked out;
  const auto held = read_whole(files, path, bytes.size(), out.failed);
  if (!out.failed.empty()) return out;
  out.replaced = held && *held != bytes;
  if (!held || out.replaced) return out;
  try {
    dannan::identity::durable_replace_file(path, std::string(begun.bytes.begin(), begun.bytes.end()), files);
  } catch (const std::runtime_error& error) {
    out.failed = error.what();
    return out;
  }
  out.left = std::make_shared<const Left>(begun);
  return out;
}

// Removes the file only while it holds `bytes`.
Looked remove_file(storage::FileSystem& files, const storage::Path& path, const Bytes& bytes) {
  Looked out;
  const auto held = read_whole(files, path, bytes.size(), out.failed);
  if (!out.failed.empty()) return out;
  if (held && *held != bytes) {
    out.replaced = true;
    return out;
  }
  const auto removed = files.remove(path);
  if (!removed.ok() && removed.error().kind != storage::ErrorClass::absent) {
    out.failed = describe(removed.error());
    return out;
  }
  const auto synced = files.sync_directory(path.parent_path());
  if (!synced.ok()) out.failed = describe(synced.error());
  return out;
}

// The tenant with a begun change made: as it is when it holds the change already, none when the fields the
// change names hold neither what it asks nor what they held before it.
std::optional<NamedTenant> made_again(const TenantEdit& edit, const NamedTenant& held) {
  if (unmet_fields(edit.change, held.record).empty()) return held;
  if (held_fields(edit.change, held.record) != edit.begun->before) return std::nullopt;
  auto out = held;
  out.record = applied(edit.change, held.record);
  return out;
}

}  // namespace

// Everything below but the guarded members runs on `strand`. Completions hold the core weakly, so one that
// lands after it is gone does nothing.
struct TenantFiles::Core : std::enable_shared_from_this<Core> {
  Core(TenantSpace& entries, TenantWrites& makes, storage::FileSystem& disk, storage::Path where, WorkerPool& pool, asio::any_io_executor executor,
       const dannan::contract::TimeSource& source, const dannan::contract::WallClock& clock, std::function<double()> spread,
       dannan::status::ScopedLogger logger, TenantFilesOptions given)
      : space(entries),
        writes(makes),
        files(disk),
        directory(std::move(where)),
        workers(pool),
        strand(asio::make_strand(std::move(executor))),
        time(source),
        wall(clock),
        draw(std::move(spread)),
        log(std::move(logger)),
        options(given) {}

  TenantSpace& space;
  TenantWrites& writes;
  storage::FileSystem& files;
  const storage::Path directory;
  WorkerPool& workers;
  const asio::strand<asio::any_io_executor> strand;
  const dannan::contract::TimeSource& time;
  const dannan::contract::WallClock& wall;
  const std::function<double()> draw;
  const dannan::status::ScopedLogger log;
  const TenantFilesOptions options;

  dannan::contract::Mutex mutex;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;
  std::shared_ptr<dannan::contract::TimeWait> wait DANNAN_GUARDED_BY(mutex);

  // On the strand.
  bool asked = false;               // the directory is to be looked at
  bool busy = false;                // a round is running, or a retry is waited for
  std::deque<std::string> waiting;  // the round's names still to take up
  std::set<std::string> named;      // logged since take_up(), so that a retry does not log them again
  std::string trouble;              // the round's first failure
  dannan::sched::RetryState retry;

  bool is_stopped() {
    dannan::contract::Lock lock(mutex);
    return stopped;
  }

  // Wraps a completion so that it runs only while this stands.
  template <class Fn>
  auto guarded(Fn fn) {
    return [weak = weak_from_this(), fn = std::move(fn)](auto result) mutable {
      const auto core = weak.lock();
      if (!core || core->is_stopped()) return;
      fn(*core, std::move(result));
    };
  }

  // `work` on a worker, then `then` on the strand with what it came to.
  template <class Work, class Then>
  void on_disk(Work work, Then then) {
    auto looked = std::make_shared<Looked>();  // written by the worker, read by the completion posted after it
    const dannan::sched::WorkContext context(dannan::sched::FrameType::loader, time.now() + options.deadline, nullptr, "tenant files");
    const auto submitted = workers.submit(
        context, [looked, work = std::move(work)](WorkerPool::Turn&) { *looked = work(); }, strand,
        guarded([looked, then](Core& core, WorkerPool::Ended ended) {
          if (ended.how == WorkerPool::End::faulted)
            looked->failed = "the disk work threw: " + ended.fault;
          else if (ended.how != WorkerPool::End::ran)
            looked->failed = std::string("the disk work did not run: ") + dannan::sched::end_name(ended.how);
          then(core, std::move(*looked));
        }));
    if (submitted.accepted) return;
    looked->failed = std::string("the workers took no more: ") + dannan::sched::refused_name(submitted.why);
    asio::post(strand,
               [looked, told = guarded([then](Core& core, Looked refused) { then(core, std::move(refused)); })]() mutable { told(std::move(*looked)); });
  }

  void advance() {
    if (busy || !asked || is_stopped()) return;
    asked = false;
    busy = true;
    trouble.clear();
    on_disk([&disk = files, where = directory] { return list_names(disk, where); },
            [](Core& core, Looked looked) {
              if (!looked.failed.empty()) return core.again(looked.failed);
              // A tenant's name comes before its change's.
              std::sort(looked.names.begin(), looked.names.end());
              core.waiting.assign(looked.names.begin(), looked.names.end());
              core.next();
            });
  }

  // A file that cannot be dealt with now does not hold up those after it.
  void next() {
    if (waiting.empty()) return trouble.empty() ? finished() : again(trouble);
    const auto name = std::move(waiting.front());
    waiting.pop_front();
    on_disk([&disk = files, path = directory / name] { return read_left(disk, path); },
            [name](Core& core, Looked looked) {
              if (!looked.failed.empty()) return core.passed_over(looked.failed);
              if (!looked.refused.empty()) return core.stays(name, looked.refused);
              if (!looked.left) return core.next();
              core.take(std::move(looked.left));
            });
  }

  void passed_over(const std::string& why) {
    if (trouble.empty()) trouble = why;
    next();
  }

  void stays(const std::string& name, const std::string& why) {
    if (named.insert(name).second) {
      const bool changes = !changed_tenant(name).empty();
      log.warn(std::string(changes ? "the change" : "the tenant") + " waiting as \"" + name + "\" is not " + (changes ? "made" : "added") +
               " and its file is left: " + why);
    }
    next();
  }

  void take(std::shared_ptr<const Left> left) {
    if (const auto* add = std::get_if<TenantAdd>(&left->order)) {
      NamedTenant wanted;
      wanted.name = left->tenant;
      wanted.record = add->record;
      return writes.add(add->identity, std::move(wanted), strand, guarded([left](Core& core, TenantSaved saved) { core.judge(left, saved); }));
    }
    if (std::get<TenantEdit>(left->order).begun) return make(std::move(left));
    space.read(options.deadline, strand, guarded([left](Core& core, EntriesRead read) {
                 if (!read.answered) return core.passed_over("the tenants could not be read: " + read.why);
                 core.begin(left, tenants_of(read.entries));
               }));
  }

  template <class Here>
  void begin(const std::shared_ptr<const Left>& left, const Here& here) {
    const NamedTenant* found = nullptr;
    auto begun = *left;
    auto& edit = std::get<TenantEdit>(begun.order);
    for (const auto& [identity, tenant] : here.tenants) {
      if (tenant.name != left->tenant) continue;
      if (found) return stays(left->name, "two tenants have that name, and it does not say which");
      found = &tenant;
      edit.begun.emplace().identity = identity;
    }
    if (!found && !here.arriving.empty()) return passed_over("there is no tenant " + left->tenant + " here yet, and some are still arriving");
    if (!found) return stays(left->name, "there is no such tenant");
    edit.begun->before = held_fields(edit.change, found->record);
    try {
      begun.bytes = encode(begun.order);
    } catch (const BadTenant& bad) {
      return stays(left->name, bad.what());
    }
    on_disk([&disk = files, path = directory / left->name, left, begun = std::move(begun)] { return put_begun(disk, path, left->bytes, begun); },
            [](Core& core, Looked looked) {
              if (!looked.failed.empty()) return core.passed_over(looked.failed);
              if (looked.replaced) core.asked = true;  // another was left meanwhile: it is taken up after this round
              if (!looked.left) return core.next();
              core.make(std::move(looked.left));
            });
  }

  void make(std::shared_ptr<const Left> left) {
    const auto identity = std::get<TenantEdit>(left->order).begun->identity;
    writes.change(
        identity, [left](const NamedTenant& held) { return made_again(std::get<TenantEdit>(left->order), held); }, strand,
        guarded([left](Core& core, TenantSaved saved) { core.judge(left, saved); }));
  }

  void judge(const std::shared_ptr<const Left>& left, const TenantSaved& saved) {
    const auto* edit = std::get_if<TenantEdit>(&left->order);
    switch (saved.outcome) {
      case Outcome::made:
        return remove(left, made(*left, saved), unclaimed(saved));
      case Outcome::absent:
        if (!edit) return remove(left, "the tenant " + left->tenant + " was added before and has ended since; its file is removed", {});
        return stays(left->name, saved.why);
      case Outcome::not_held:
        return stays(left->name, "since it was begun another has written some of its fields (" + changed_fields(edit->change) +
                                     "); if it is still wanted, remove the file and leave it again");
      case Outcome::duplicate:
      case Outcome::refused:
        return stays(left->name, saved.why);
      case Outcome::busy:
      case Outcome::unavailable:
      case Outcome::unknown:
        return passed_over("the tenant " + left->tenant + ": " + saved.why);
    }
  }

  std::string made(const Left& left, const TenantSaved& saved) const {
    std::string out = "the tenant " + left.tenant;
    if (const auto* edit = std::get_if<TenantEdit>(&left.order)) {
      const auto now = static_cast<int64_t>(wall.unix_ms() / 1000);
      out += " is changed (" + changed_fields(edit->change) + "), " + std::to_string(std::max<int64_t>(0, now - edit->change.left)) + " s after it was asked";
    } else {
      out += " is added";
    }
    if (saved.sought == 0) return out + "; it was so already";
    return out + "; " + std::to_string(saved.held) + " of " + std::to_string(saved.sought) + " members hold it";
  }

  // The claims not had, for the operator to act on; empty when all are.
  static std::string unclaimed(const TenantSaved& saved) {
    std::string out;
    for (const auto& [key, state] : saved.claims.states) {
      if (state != ClaimState::confirmed) out += (out.empty() ? "" : ", ") + key + " (" + std::string(claim_state_name(state)) + ")";
    }
    return out;
  }

  // The file has done its work.
  void remove(std::shared_ptr<const Left> left, std::string done, std::string lacking) {
    on_disk([&disk = files, path = directory / left->name, left] { return remove_file(disk, path, left->bytes); },
            [left, done = std::move(done), lacking = std::move(lacking)](Core& core, Looked looked) {
              if (!looked.failed.empty()) return core.passed_over(looked.failed);
              core.log.info(done);
              if (!lacking.empty()) core.log.warn("the tenant " + left->tenant + " does not have all it asks for: " + lacking);
              if (looked.replaced) core.asked = true;  // another was left meanwhile: it is taken up after this round
              core.next();
            });
  }

  void finished() {
    busy = false;
    if (retry.consecutive_failures() > 0) log.info("the waiting tenants were taken up after " + std::to_string(retry.consecutive_failures()) + " failures");
    retry.succeeded();
    advance();
  }

  // What is asked meanwhile waits with it.
  void again(const std::string& why) {
    if (retry.consecutive_failures() == 0)
      log.warn("the waiting tenants are not all taken up: " + why + "; retrying");
    else
      log.debug("the waiting tenants are still not all taken up: " + why);
    const auto now = time.now();
    const auto whole = retry.failed(options.retry, now).value_or(options.retry.max_backoff);
    // Up to half of it early, so that two nodes that failed together do not try again together.
    const auto delay = whole - std::chrono::milliseconds(static_cast<int64_t>(static_cast<double>(whole.count()) * draw() / 2));
    auto armed = dannan::contract::TimeWait::start(strand, time, now + delay, [weak = weak_from_this()] {
      const auto core = weak.lock();
      if (!core || core->is_stopped()) return;
      core->busy = false;
      core->asked = true;
      core->advance();
    });
    dannan::contract::Lock lock(mutex);
    if (stopped)
      armed->cancel();
    else
      wait = std::move(armed);
  }
};

TenantFiles::TenantFiles(TenantSpace& space, TenantWrites& writes, storage::FileSystem& files, storage::Path directory, WorkerPool& workers,
                         asio::any_io_executor executor, const dannan::contract::TimeSource& time, const dannan::contract::WallClock& wall,
                         std::function<double()> draw, dannan::status::ScopedLogger log, TenantFilesOptions options)
    : _core(std::make_shared<Core>(space, writes, files, std::move(directory), workers, std::move(executor), time, wall, std::move(draw), std::move(log),
                                   options)) {}

TenantFiles::~TenantFiles() { stop(); }

void TenantFiles::take_up() {
  asio::post(_core->strand, [weak = std::weak_ptr<Core>(_core)] {
    const auto core = weak.lock();
    if (!core) return;
    core->named.clear();
    core->asked = true;
    core->advance();
  });
}

void TenantFiles::stop() {
  std::shared_ptr<dannan::contract::TimeWait> wait;
  {
    dannan::contract::Lock lock(_core->mutex);
    _core->stopped = true;
    wait = std::move(_core->wait);
  }
  if (wait) wait->cancel();
}

}  // namespace aonbharr::names
