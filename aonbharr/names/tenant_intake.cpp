//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_intake.h"

#include <algorithm>
#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <chrono>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "aonbharr/names/adopt.h"
#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_change.h"
#include "aonbharr/names/tenant_loader.h"
#include "dannan/contract/thread_safety.h"
#include "dannan/contract/time_wait.h"
#include "dannan/identity/durable_file.h"
#include "dannan/identity/node_id.h"

namespace aonbharr::names {

namespace {

namespace asio = boost::asio;
namespace storage = dannan::storage;
using dagda::store::Bytes;
using dannan::sched::WorkerPool;

// Held while tenants are changed, whichever node changes them.
constexpr const char* change_lease = "change";

using Outcome = TenantWritten::Outcome;

// A request's file, left and not yet answered.
struct Pending {
  std::string tenant;
  Bytes bytes;  // what it holds
  asio::any_io_executor executor;
  std::function<void(TenantWritten)> completion;
  std::shared_ptr<dannan::contract::TimeWait> deadline;
};

void tell(const asio::any_io_executor& executor, std::function<void(TenantWritten)> completion, TenantWritten written) {
  asio::post(executor, [completion = std::move(completion), written = std::move(written)]() mutable { completion(std::move(written)); });
}

// A file taken up.
struct Left {
  std::string name;
  std::string tenant;
  Bytes bytes;                         // what it held, and so what may be removed
  std::optional<TenantChange> change;  // none: the bytes are a record
};

// What a piece of disk work came to.
struct Looked {
  std::string failed;                // why, when it did not happen: the round is tried again
  std::string refused;               // why the file is neither a record nor a change: it is left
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
  const auto fail = [&out](const storage::Error& error) {
    if (error.kind != storage::ErrorClass::absent) out.failed = describe(error);
    return out;
  };
  Left left;
  left.name = path.filename().string();
  const bool changes = !changed_tenant(left.name).empty();
  left.tenant = changes ? std::string(changed_tenant(left.name)) : left.name;
  if (!is_tenant_id(left.tenant)) {
    out.refused = "its name is neither a tenant id nor a change's";
    return out;
  }
  const auto entry = files.stat(path);
  if (!entry.ok()) return fail(entry.error());
  if (entry.value().type != storage::EntryType::file) {
    out.refused = "it is not a file";
    return out;
  }
  auto bytes = read_whole(files, path, changes ? tenant_change_max_bytes : tenant_max_bytes, out.failed);
  if (!bytes) return out;
  left.bytes = std::move(*bytes);
  try {
    if (changes)
      left.change = decode_tenant_change(left.bytes);
    else
      (void)decode_tenant(left.bytes);
    out.left = std::make_shared<const Left>(std::move(left));
  } catch (const BadTenant& bad) {
    out.refused = bad.what();
  }
  return out;
}

// Puts `begun` in the file's place, synced, only while it holds `bytes`; none when another is there,
// or none.
Looked put_base(storage::FileSystem& files, const storage::Path& path, const Bytes& bytes, const Left& begun) {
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

// The file again: `left` while it holds what it held.
Looked look_again(storage::FileSystem& files, const storage::Path& path, std::shared_ptr<const Left> left) {
  Looked out;
  const auto held = read_whole(files, path, left->bytes.size(), out.failed);
  out.replaced = held && *held != left->bytes;
  if (held && !out.replaced) out.left = std::move(left);
  return out;
}

// Leaves a request's file, only where none is: one there already is `replaced`.
Looked leave_request(storage::FileSystem& files, const storage::Path& path, const Bytes& bytes) {
  Looked out;
  try {
    dannan::identity::durable_create_file(path, std::string(bytes.begin(), bytes.end()), files);
  } catch (const std::filesystem::filesystem_error& error) {
    if (error.code() == std::errc::file_exists)
      out.replaced = true;
    else
      out.failed = error.what();
  } catch (const std::runtime_error& error) {
    out.failed = error.what();
  }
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

}  // namespace

// Everything below but the guarded members runs on `strand`. Completions hold the core weakly, so
// one that lands after the intake is gone does nothing.
struct TenantIntake::Core : std::enable_shared_from_this<Core> {
  Core(dagda::Context& context, const dannan::Nodes& members, TenantWitness& asks, storage::FileSystem& disk, storage::Path where, WorkerPool& pool,
       asio::any_io_executor executor, const dannan::contract::TimeSource& source, const dannan::contract::WallClock& clock, std::function<double()> spread,
       dannan::status::ScopedLogger logger, TenantIntakeOptions given)
      : store(context),
        nodes(members),
        witness(asks),
        files(disk),
        directory(std::move(where)),
        workers(pool),
        strand(asio::make_strand(std::move(executor))),
        time(source),
        wall(clock),
        draw(std::move(spread)),
        log(std::move(logger)),
        options(given) {}

  dagda::Context& store;
  const dannan::Nodes& nodes;
  TenantWitness& witness;
  storage::FileSystem& files;
  const storage::Path directory;
  WorkerPool& workers;
  const asio::strand<asio::any_io_executor> strand;
  const dannan::contract::TimeSource& time;
  const dannan::contract::WallClock& wall;
  const std::function<double()> draw;  // on the strand
  const dannan::status::ScopedLogger log;
  const TenantIntakeOptions options;

  dannan::contract::Mutex mutex;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;
  std::shared_ptr<dannan::contract::TimeWait> wait DANNAN_GUARDED_BY(mutex);
  std::map<std::string, Pending> pending DANNAN_GUARDED_BY(mutex);  // by file name: bounded by the tenants

  // On the strand.
  bool asked = false;               // the directory is to be looked at
  bool busy = false;                // a round is running, or a retry is waited for
  std::deque<std::string> waiting;  // the round's names still to take up
  std::set<std::string> named;      // logged since take_up(), so that a retry does not log them again
  std::string trouble;              // the round's first failure
  std::optional<dagda::heads::SpaceId> space;
  bool leased = false;        // this round holds the lease for changes
  std::size_t compared = 0;   // the peers that answered for the last change
  bool said_unknown = false;  // logged that an outcome is not known, since the last round that went well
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
    leased = false;
    trouble.clear();
    on_disk([&disk = files, where = directory] { return list_names(disk, where); },
            [](Core& core, Looked looked) {
              if (!looked.failed.empty()) return core.failed(std::move(looked.failed));
              // A record's name comes before its change's.
              std::sort(looked.names.begin(), looked.names.end());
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
    on_disk([&disk = files, path = directory / name] { return read_left(disk, path); },
            [name](Core& core, Looked looked) {
              if (!looked.failed.empty()) return core.passed_over(std::move(looked.failed));
              if (!looked.refused.empty()) core.stays(name, looked.refused);
              if (!looked.left) return core.next();
              core.take(std::move(looked.left));
            });
  }

  void passed_over(std::string why) {
    if (trouble.empty()) trouble = std::move(why);
    next();
  }

  void stays(const std::string& name, const std::string& why) {
    if (!named.insert(name).second) return;
    if (changed_tenant(name).empty())
      log.warn("the tenant waiting as \"" + name + "\" is not added and its file is left: " + why);
    else
      log.warn("the change waiting as \"" + name + "\" is not made and its file is left: " + why);
  }

  // The agreed roster counts a member that cannot be reached, where the roster drops it.
  void take(std::shared_ptr<const Left> left) {
    if (leased) return ask(std::move(left), false);
    std::string away;
    for (const auto& id : nodes.partition().unreachable) away += (away.empty() ? "" : ", ") + dannan::identity::to_string(id) + " did not answer";
    if (!away.empty()) return apart(*left, false, away);
    space ? lease(std::move(left)) : open(std::move(left));
  }

  // Every member is asked, before the write and again after it: a commit is finished when its writer
  // alone holds it, so any member may hold a record no other has, and only their answers say that it
  // is made. The lease puts two nodes' writes in order; it does not stand in for the answers.
  void ask(std::shared_ptr<const Left> left, bool written) {
    witness.ask(left->tenant, strand, guarded([left, written](Core& core, TenantAsked heard) {
                  // This node's own look fails too when its peers are away: the members are what to name.
                  const auto why = heard.failed.empty() || !heard.answers.silent.empty() ? disagreement(heard.answers) : heard.failed;
                  if (!why.empty()) return core.apart(*left, written || (heard.record && heard.record->value == left->bytes), why);
                  left->change ? core.judge(left, heard) : core.judge_new(left, heard, written);
                }));
  }

  // The members do not all answer, or do not agree. What may have been written already is not said to
  // be made or not made, and is logged though an earlier failure was.
  void apart(const Left& left, bool written, const std::string& why) {
    const std::string made = left.change ? "changed" : "added";
    if (!written && !(left.change && left.change->base))
      return failed("a tenant is " + made + " only when every member of the agreed roster answers and holds the same record, and " + why +
                    ": bring back a member that is away, and the tenant " + left.tenant + " is " + made);
    auto unknown = "whether the tenant " + left.tenant + " is " + made + " is not known: " + why + "; its file is kept, and the members are asked again";
    if (!said_unknown && retry.consecutive_failures() > 0) log.warn(unknown);
    said_unknown = true;
    failed(std::move(unknown));
  }

  // A retired tenant's record is there still, emptied, so its id is never used again.
  void judge_new(std::shared_ptr<const Left> left, const TenantAsked& heard, bool written) {
    if (!heard.record) return written ? failed("the tenant " + left->tenant + " was written and is not there") : create(std::move(left));
    if (heard.record->value == left->bytes) return remove(std::move(left), heard.record->value);
    refuse(std::move(left), Outcome::duplicate, "that id has a record already, in use or retired, and it is not this one");
  }

  // Only while its file is there still.
  void create(std::shared_ptr<const Left> left) {
    on_disk([&disk = files, path = directory / left->name, left] { return look_again(disk, path, left); },
            [](Core& core, Looked looked) {
              if (!looked.failed.empty()) return core.passed_over(std::move(looked.failed));
              if (looked.replaced) core.asked = true;  // another was left meanwhile: it is taken up after this round
              if (!looked.left) return core.next();
              core.add(std::move(looked.left));
            });
  }

  void add(std::shared_ptr<const Left> left) {
    std::vector<dagda::heads::RegisterOp> ops{dagda::heads::RegisterOp::put(left->tenant, left->bytes, {}, {}, dagda::heads::RegisterExpect::absent())};
    store.registers().commit(*space, std::move(ops), options.deadline, strand, guarded([left](Core& core, dagda::RegisterEvidence made) {
      if (made.conflict) return core.failed("the tenant " + left->tenant + " was written while it was being added");
      if (!made.mutation.finished) return core.failed("writing the tenant " + left->tenant + ": " + made.mutation.why);
      core.ask(left, true);
    }));
  }

  void judge(std::shared_ptr<const Left> left, const TenantAsked& heard) {
    const auto& base = left->change->base;
    compared = heard.answers.peers.size();
    if (!heard.record) return refuse(std::move(left), Outcome::absent, "there is no such tenant");
    const auto held = heard.record->version();
    Bytes record;
    std::string unmet;
    try {
      const auto tenant = decode_tenant(heard.record->value);
      unmet = unmet_fields(*left->change, tenant);
      record = encode(applied(*left->change, tenant));
    } catch (const BadTenant& bad) {
      return refuse(std::move(left), Outcome::refused, std::string("the record there cannot be read, or cannot carry it: ") + bad.what());
    }
    if (unmet.empty()) return remove(left, heard.record->value);
    if (!base) return begin(std::move(left), std::move(record), held);
    if (*base == held) return replace(std::move(left), std::move(record), held);
    refuse(std::move(left), Outcome::changed,
           "the record was written by another since this change was begun, and does not hold its " + unmet +
               "; if the change is still wanted, remove the file and leave it again");
  }

  // An operator's file is left and named. A request's is answered and removed: its caller knows, and
  // nobody else would take it away.
  void refuse(std::shared_ptr<const Left> left, Outcome outcome, const std::string& why) {
    if (!answer(left->name, left->bytes, outcome, why)) {
      stays(left->name, why);
      return next();
    }
    log.info("the write asked for the tenant " + left->tenant + " is not made (" + outcome_name(outcome) + "), and its file is removed: " + why);
    on_disk([&disk = files, path = directory / left->name, left] { return remove_file(disk, path, left->bytes); },
            [](Core& core, Looked looked) {
              if (!looked.failed.empty()) return core.passed_over(std::move(looked.failed));
              if (looked.replaced) core.asked = true;
              core.next();
            });
  }

  // The version the change is made to goes into its file, durably, before the record is written: a
  // rerun can then tell a change never made from one made and since written over.
  void begin(std::shared_ptr<const Left> left, Bytes record, dagda::heads::RegisterVersion read) {
    auto begun = *left;
    begun.change->base = read;
    begun.bytes = encode(*begun.change);
    on_disk([&disk = files, path = directory / left->name, left, begun = std::move(begun)] { return put_base(disk, path, left->bytes, begun); },
            [record = std::move(record), read](Core& core, Looked looked) {
              if (!looked.failed.empty()) return core.passed_over(std::move(looked.failed));
              if (looked.replaced) core.asked = true;  // another was left meanwhile: it is taken up after this round
              if (!looked.left) return core.next();
              core.replace(std::move(looked.left), record, read);
            });
  }

  void replace(std::shared_ptr<const Left> left, Bytes record, dagda::heads::RegisterVersion read) {
    std::vector<dagda::heads::RegisterOp> ops{dagda::heads::RegisterOp::put(left->tenant, std::move(record), {}, {}, dagda::heads::RegisterExpect::at(read))};
    store.registers().commit(*space, std::move(ops), options.deadline, strand, guarded([left](Core& core, dagda::RegisterEvidence made) {
      if (made.conflict) return core.failed("the tenant " + left->tenant + " was written while it was being changed");
      if (!made.mutation.finished) return core.failed("changing the tenant " + left->tenant + ": " + made.mutation.why);
      core.ask(left, true);
    }));
  }

  void open(std::shared_ptr<const Left> left) {
    store.registers().open(tenants_space, dagda::Context::Registers::defaults(), options.deadline, strand,
                           guarded([left](Core& core, dagda::SpaceOpened opened) {
                             if (!opened.opened && !is_open_here(core.store, opened.space, core.strand))
                               return core.failed("opening " + std::string(tenants_space) + ": " + opened.why);
                             core.space = opened.space;
                             core.take(left);
                           }));
  }

  // A lease not had for want of an answer is put down to the members that gave none.
  void lease(std::shared_ptr<const Left> left) {
    store.leases().acquire(tenants_space, change_lease, options.deadline, strand, guarded([left](Core& core, dagda::lease::Acquisition got) {
                             using Outcome = dagda::lease::Acquisition::Outcome;
                             if (got.outcome != Outcome::held && got.outcome != Outcome::taken) {
                               const auto why =
                                   std::string("the lease for changing tenants is not had (") + dagda::lease::outcome_name(got.outcome) + "): " + got.why;
                               return core.witness.ask(left->tenant, core.strand, core.guarded([left, why](Core& self, TenantAsked heard) {
                                 const auto silent = heard.answers.silent.empty() ? std::string() : disagreement(heard.answers);
                                 silent.empty() ? self.failed(why) : self.apart(*left, false, silent);
                               }));
                             }
                             core.leased = true;
                             core.take(left);
                           }));
  }

  // The register holds what the file asks, so the file has done its work.
  // `record` is what the members hold.
  void remove(std::shared_ptr<const Left> left, Bytes record) {
    on_disk([&disk = files, path = directory / left->name, left] { return remove_file(disk, path, left->bytes); },
            [left, record = std::move(record)](Core& core, Looked looked) {
              if (!looked.failed.empty()) return core.passed_over(std::move(looked.failed));
              core.log.info(left->change ? core.changed(*left) : "the tenant " + left->tenant + " is added");
              if (!looked.replaced) core.answer(left->name, left->bytes, Outcome::made, {}, record);
              if (looked.replaced) core.asked = true;  // another was left meanwhile: it is taken up after this round
              core.next();
            });
  }

  std::string changed(const Left& left) const {
    const auto now = static_cast<int64_t>(wall.unix_ms() / 1000);
    const auto waited = std::max<int64_t>(0, now - left.change->left);
    return "the tenant " + left.tenant + " is changed (" + changed_fields(*left.change) + "); peers compared: " + std::to_string(compared) +
           "; the change had waited " + std::to_string(waited) + " s";
  }

  // Answers the request whose file this is, if it is one; `bytes` empty for any.
  bool answer(const std::string& name, const Bytes& bytes, Outcome outcome, std::string why, Bytes record = {}) {
    std::optional<Pending> found;
    {
      dannan::contract::Lock lock(mutex);
      const auto it = pending.find(name);
      if (it == pending.end() || (!bytes.empty() && it->second.bytes != bytes)) return false;
      found = std::move(it->second);
      pending.erase(it);
    }
    if (found->deadline) found->deadline->cancel();
    tell(found->executor, std::move(found->completion), TenantWritten{outcome, std::move(why), std::move(record)});
    return true;
  }

  bool waits_for(const std::string& tenant) {
    dannan::contract::Lock lock(mutex);
    return std::any_of(pending.begin(), pending.end(), [&](const auto& one) { return one.second.tenant == tenant; });
  }

  // The members are asked first, and what they hold refuses a request with nothing written.
  void requested(TenantWrite asked, asio::any_io_executor executor, std::function<void(TenantWritten)> completion) {
    const auto say = [executor, completion](Outcome outcome, std::string why, Bytes record = {}) {
      tell(executor, completion, TenantWritten{outcome, std::move(why), std::move(record)});
    };
    if (!is_tenant_id(asked.tenant)) return say(Outcome::refused, "a tenant id outside the grammar");
    if (waits_for(asked.tenant)) return say(Outcome::busy, "another write for the tenant " + asked.tenant + " waits");
    if (!space) {
      // As a round does: the members cannot be asked of a space not open here.
      store.registers().open(tenants_space, dagda::Context::Registers::defaults(), options.deadline, strand,
                             [weak = weak_from_this(), asked = std::move(asked), executor, completion, say](dagda::SpaceOpened opened) mutable {
                               const auto core = weak.lock();
                               if (!core || core->is_stopped()) return say(Outcome::unavailable, "the intake has stopped");
                               if (!opened.opened && !is_open_here(core->store, opened.space, core->strand))
                                 return say(Outcome::unavailable, "opening " + std::string(tenants_space) + ": " + opened.why);
                               core->space = opened.space;
                               core->requested(std::move(asked), std::move(executor), std::move(completion));
                             });
      return;
    }
    const auto tenant = asked.tenant;
    witness.ask(tenant, strand, [weak = weak_from_this(), asked = std::move(asked), executor, completion, say](TenantAsked heard) mutable {
      const auto core = weak.lock();
      if (!core || core->is_stopped()) return say(Outcome::unavailable, "the intake has stopped");
      core->prepare(std::move(asked), heard, std::move(executor), std::move(completion), say);
    });
  }

  template <class Say>
  void prepare(TenantWrite asked, const TenantAsked& heard, asio::any_io_executor executor, std::function<void(TenantWritten)> completion, const Say& say) {
    const auto why = heard.failed.empty() || !heard.answers.silent.empty() ? disagreement(heard.answers) : heard.failed;
    if (!why.empty()) return say(Outcome::unavailable, "every member of the agreed roster must answer and hold the same record, and " + why);
    std::string name = asked.tenant;
    Bytes bytes;
    try {
      if (asked.kind == TenantWrite::Kind::add) {
        if (heard.record) return say(Outcome::duplicate, "that id has a record already, in use or retired");
        bytes = encode(asked.record);
      } else {
        if (!heard.record) return say(Outcome::absent, "there is no such tenant");
        if (asked.matches && !asked.matches(heard.record->value)) return say(Outcome::changed, "the record held is not the one read");
        const auto held = decode_tenant(heard.record->value);
        auto change = whole_settings(asked.record, held);
        if (unmet_fields(change, held).empty()) return say(Outcome::made, {}, heard.record->value);
        change.left = static_cast<int64_t>(wall.unix_ms() / 1000);
        change.base = heard.record->version();
        bytes = encode(change);
        name += tenant_change_suffix;
      }
    } catch (const BadTenant& bad) {
      return say(Outcome::refused, bad.what());
    }
    if (waits_for(asked.tenant)) return say(Outcome::busy, "another write for the tenant " + asked.tenant + " waits");
    auto deadline = dannan::contract::TimeWait::start(strand, time, time.now() + options.request_deadline, [weak = weak_from_this(), name] {
      const auto core = weak.lock();
      if (core) core->answer(name, {}, Outcome::unknown, "not confirmed by the deadline; its file is kept, and it is made when every member answers");
    });
    {
      dannan::contract::Lock lock(mutex);
      pending.emplace(name, Pending{asked.tenant, bytes, std::move(executor), std::move(completion), std::move(deadline)});
    }
    on_disk([&disk = files, path = directory / name, bytes] { return leave_request(disk, path, bytes); },
            [name, bytes](Core& core, Looked looked) {
              if (looked.replaced) return (void)core.answer(name, bytes, Outcome::busy, "a file for the tenant waits already");
              if (!looked.failed.empty()) return (void)core.answer(name, bytes, Outcome::unavailable, "leaving its file: " + looked.failed);
              core.named.erase(name);
              core.asked = true;
              core.advance();
            });
  }

  void finished() { let_go({}); }

  void failed(std::string why) {
    waiting.clear();
    let_go(std::move(why));
  }

  // Gives the lease back if the record names this node, whichever round or run of it took the lease:
  // while this node stands, no other may take it. `why` is empty for a round that went well.
  void let_go(std::string why) {
    const auto held = store.leases().read(tenants_space, change_lease);
    if (!held || held->holder != nodes.self().id) return ended(std::move(why));
    store.leases().release(tenants_space, change_lease, *held, options.deadline, strand, guarded([why](Core& core, dagda::lease::Release gone) {
                             core.ended(why.empty() && !gone.released ? "giving back the lease for changing tenants: " + gone.why : why);
                           }));
  }

  void ended(std::string why) {
    if (!why.empty()) return again(std::move(why));
    busy = false;
    if (retry.consecutive_failures() > 0) log.info("the waiting tenants were taken up after " + std::to_string(retry.consecutive_failures()) + " failures");
    // Only now is the lease given back for certain: its release is a write the members confirm.
    log.debug("a round over the waiting tenants has ended");
    retry.succeeded();
    said_unknown = false;
    advance();
  }

  // Discipline 2: the one work-item policy, waited on the injected time. What is asked meanwhile
  // waits with it.
  void again(std::string why) {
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

TenantIntake::TenantIntake(dagda::Context& store, const dannan::Nodes& nodes, TenantWitness& witness, storage::FileSystem& files, storage::Path directory,
                           WorkerPool& workers, asio::any_io_executor executor, const dannan::contract::TimeSource& time,
                           const dannan::contract::WallClock& wall, std::function<double()> draw, dannan::status::ScopedLogger log, TenantIntakeOptions options)
    : _core(std::make_shared<Core>(store, nodes, witness, files, std::move(directory), workers, std::move(executor), time, wall, std::move(draw),
                                   std::move(log), options)) {}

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

const char* outcome_name(TenantWritten::Outcome outcome) {
  using Outcome = TenantWritten::Outcome;
  switch (outcome) {
    case Outcome::made:
      return "made";
    case Outcome::duplicate:
      return "duplicate";
    case Outcome::absent:
      return "absent";
    case Outcome::changed:
      return "changed";
    case Outcome::busy:
      return "busy";
    case Outcome::refused:
      return "refused";
    case Outcome::unavailable:
      return "unavailable";
    case Outcome::unknown:
      return "unknown";
  }
  return "unknown";
}

void TenantIntake::request(TenantWrite asked, asio::any_io_executor executor, std::function<void(TenantWritten)> completion) {
  asio::post(_core->strand, [weak = std::weak_ptr<Core>(_core), asked = std::move(asked), executor, completion = std::move(completion)]() mutable {
    const auto core = weak.lock();
    if (!core || core->is_stopped()) return tell(executor, std::move(completion), TenantWritten{Outcome::unavailable, "the intake has stopped", {}});
    core->requested(std::move(asked), std::move(executor), std::move(completion));
  });
}

void TenantIntake::stop() {
  std::shared_ptr<dannan::contract::TimeWait> wait;
  std::map<std::string, Pending> pending;
  {
    dannan::contract::Lock lock(_core->mutex);
    _core->stopped = true;
    wait = std::move(_core->wait);
    pending.swap(_core->pending);
  }
  if (wait) wait->cancel();
  for (auto& [name, one] : pending) {
    if (one.deadline) one.deadline->cancel();
    tell(one.executor, std::move(one.completion), TenantWritten{Outcome::unknown, "the intake stopped; its file is kept", {}});
  }
}

}  // namespace aonbharr::names
