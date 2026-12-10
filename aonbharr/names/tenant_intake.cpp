//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_intake.h"

#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <cstdint>
#include <deque>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/adopt.h"
#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_loader.h"
#include "dannan/contract/thread_safety.h"
#include "dannan/contract/time_wait.h"

namespace aonbharr::names {

namespace {

namespace asio = boost::asio;
namespace storage = dannan::storage;
using dagda::store::Bytes;
using dannan::sched::WorkerPool;

// What a piece of disk work came to.
struct Looked {
  std::string failed;              // why, when it did not happen: the round is tried again
  std::string refused;             // why the file is not a record: it is left
  std::vector<std::string> names;  // of the directory
  std::optional<Bytes> record;     // of one file, none when it has gone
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

Looked read_record(storage::FileSystem& files, const storage::Path& path) {
  Looked out;
  const auto fail = [&out](const storage::Error& error) {
    if (error.kind != storage::ErrorClass::absent) out.failed = describe(error);
    return out;
  };
  if (!is_tenant_id(path.filename().string())) {
    out.refused = "its name is not a tenant id";
    return out;
  }
  const auto entry = files.stat(path);
  if (!entry.ok()) return fail(entry.error());
  if (entry.value().type != storage::EntryType::file) {
    out.refused = "it is not a file";
    return out;
  }
  auto file = files.open(path, storage::OpenMode::reading());
  if (!file.ok()) return fail(file.error());
  // One byte past the bound tells a file over it, whatever size it was said to have.
  Bytes bytes(tenant_max_bytes + 1);
  const auto got = file.value()->read_at(0, bytes);
  if (!got.ok()) return fail(got.error());
  bytes.resize(got.value());
  try {
    (void)decode_tenant(bytes);
    out.record = std::move(bytes);
  } catch (const BadTenant& bad) {
    out.refused = bad.what();
  }
  return out;
}

Looked remove_file(storage::FileSystem& files, const storage::Path& path) {
  Looked out;
  const auto removed = files.remove(path);
  if (!removed.ok() && removed.error().kind != storage::ErrorClass::absent) {
    out.failed = describe(removed.error());
    return out;
  }
  const auto synced = files.sync_directory(path.parent_path());
  if (!synced.ok()) out.failed = describe(synced.error());
  return out;
}

}  // namespace

// Everything below but the guarded members runs on `strand`. Completions hold the core weakly, so
// one that lands after the intake is gone does nothing.
struct TenantIntake::Core : std::enable_shared_from_this<Core> {
  Core(dagda::Context& context, storage::FileSystem& disk, storage::Path where, WorkerPool& pool, asio::any_io_executor executor,
       const dannan::contract::TimeSource& source, dannan::status::ScopedLogger logger, TenantIntakeOptions given)
      : store(context),
        files(disk),
        directory(std::move(where)),
        workers(pool),
        strand(asio::make_strand(std::move(executor))),
        time(source),
        log(std::move(logger)),
        options(given) {}

  dagda::Context& store;
  storage::FileSystem& files;
  const storage::Path directory;
  WorkerPool& workers;
  const asio::strand<asio::any_io_executor> strand;
  const dannan::contract::TimeSource& time;
  const dannan::status::ScopedLogger log;
  const TenantIntakeOptions options;

  dannan::contract::Mutex mutex;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;
  std::shared_ptr<dannan::contract::TimeWait> wait DANNAN_GUARDED_BY(mutex);

  // On the strand.
  bool asked = false;               // the directory is to be looked at
  bool busy = false;                // a round is running, or a retry is waited for
  std::deque<std::string> waiting;  // the round's names still to take up
  std::set<std::string> named;      // logged since take_up(), so that a retry does not log them again
  std::string trouble;              // the round's first failure
  std::optional<dagda::heads::SpaceId> space;
  bool current = false;  // this round has read the space's converged head
  dannan::sched::RetryState retry;

  bool is_stopped() {
    dannan::contract::Lock lock(mutex);
    return stopped;
  }

  // Wraps a completion so it runs on the strand only while the intake stands.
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
    const dannan::sched::WorkContext context(dannan::sched::FrameType::loader, time.now() + options.deadline, nullptr, "tenant intake");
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
    current = false;
    trouble.clear();
    on_disk([&disk = files, where = directory] { return list_names(disk, where); },
            [](Core& core, Looked looked) {
              if (!looked.failed.empty()) return core.failed(std::move(looked.failed));
              core.waiting.assign(looked.names.begin(), looked.names.end());
              core.next();
            });
  }

  // A file the disk failed on does not hold up those after it; a store that fails would fail them
  // all, so it ends the round.
  void next() {
    if (waiting.empty()) return trouble.empty() ? finished() : failed(std::move(trouble));
    const auto name = std::move(waiting.front());
    waiting.pop_front();
    on_disk([&disk = files, path = directory / name] { return read_record(disk, path); },
            [name](Core& core, Looked looked) {
              if (!looked.failed.empty()) return core.passed_over(std::move(looked.failed));
              if (!looked.refused.empty()) core.left(name, looked.refused);
              if (!looked.record) return core.next();
              core.write(name, std::move(*looked.record));
            });
  }

  void passed_over(std::string why) {
    if (trouble.empty()) trouble = std::move(why);
    next();
  }

  void left(const std::string& name, const std::string& why) {
    if (named.insert(name).second) log.warn("the tenant waiting as \"" + name + "\" is not added and its file is left: " + why);
  }

  void write(const std::string& id, const Bytes& record) {
    if (!space) return open(id, record);
    if (!current) return read_head(id, record);
    std::vector<dagda::heads::RegisterOp> ops{dagda::heads::RegisterOp::put(id, record, {}, {}, dagda::heads::RegisterExpect::absent())};
    store.registers().commit(*space, std::move(ops), options.deadline, strand, guarded([id, record](Core& core, dagda::RegisterEvidence made) {
      if (made.conflict) {
        if (made.found && made.found->value == record) return core.remove(id);
        core.left(id, "that tenant has a record already");
        return core.next();
      }
      if (!made.mutation.finished) return core.failed("writing the tenant " + id + ": " + made.mutation.why);
      core.remove(id);
    }));
  }

  void open(const std::string& id, const Bytes& record) {
    store.registers().open(tenants_space, dagda::Context::Registers::defaults(), options.deadline, strand,
                           guarded([id, record](Core& core, dagda::SpaceOpened opened) {
                             if (!opened.opened && !is_open_here(core.store, opened.space, core.strand))
                               return core.failed("opening " + std::string(tenants_space) + ": " + opened.why);
                             core.space = opened.space;
                             core.write(id, record);
                           }));
  }

  // The condition is judged on the head this node holds, so it is brought up to its peers' first.
  void read_head(const std::string& id, const Bytes& record) {
    store.heads().read(*space, dagda::HeadRead::converged, options.deadline, strand, guarded([id, record](Core& core, dagda::HeadReadEvidence read) {
      if (!read.finished) return core.failed("reading " + std::string(tenants_space) + "'s head: " + read.why);
      core.current = true;
      core.write(id, record);
    }));
  }

  // The register holds the record, so the file has done its work.
  void remove(const std::string& id) {
    on_disk([&disk = files, path = directory / id] { return remove_file(disk, path); },
            [id](Core& core, Looked looked) {
              if (!looked.failed.empty()) return core.passed_over(std::move(looked.failed));
              core.log.info("the tenant " + id + " is added");
              core.next();
            });
  }

  void finished() {
    busy = false;
    if (retry.consecutive_failures() > 0) log.info("the waiting tenants were taken up after " + std::to_string(retry.consecutive_failures()) + " failures");
    retry.succeeded();
    advance();
  }

  // Discipline 2: the one work-item policy, waited on the injected time. What is asked meanwhile
  // waits with it.
  void failed(std::string why) {
    waiting.clear();
    if (retry.consecutive_failures() == 0) log.warn("the waiting tenants are not all taken up: " + why + "; retrying");
    const auto now = time.now();
    const auto delay = retry.failed(options.retry, now).value_or(options.retry.max_backoff);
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

TenantIntake::TenantIntake(dagda::Context& store, storage::FileSystem& files, storage::Path directory, WorkerPool& workers, asio::any_io_executor executor,
                           const dannan::contract::TimeSource& time, dannan::status::ScopedLogger log, TenantIntakeOptions options)
    : _core(std::make_shared<Core>(store, files, std::move(directory), workers, std::move(executor), time, std::move(log), options)) {}

TenantIntake::~TenantIntake() { stop(); }

void TenantIntake::take_up() {
  asio::post(_core->strand, [weak = std::weak_ptr<Core>(_core)] {
    const auto core = weak.lock();
    if (!core) return;
    core->named.clear();
    core->asked = true;
    core->advance();
  });
}

void TenantIntake::stop() {
  std::shared_ptr<dannan::contract::TimeWait> wait;
  {
    dannan::contract::Lock lock(_core->mutex);
    _core->stopped = true;
    wait = std::move(_core->wait);
  }
  if (wait) wait->cancel();
}

}  // namespace aonbharr::names
