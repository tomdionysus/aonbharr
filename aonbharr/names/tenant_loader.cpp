//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_loader.h"

#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <optional>
#include <utility>

#include "aonbharr/names/adopt.h"
#include "aonbharr/names/tenant_entry.h"
#include "dannan/contract/published.h"
#include "dannan/contract/thread_safety.h"
#include "dannan/contract/time_wait.h"

namespace aonbharr::names {

namespace {

namespace asio = boost::asio;
using dagda::heads::HeadIdentity;
using dagda::heads::Register;

// The registers read so far, by key, either served or refused: one load or one catch-up's copy.
struct Records {
  std::map<std::string, Tenant> served;
  std::map<std::string, std::string> refused;                // key to why
  std::map<std::string, dannan::identity::Hash256> digests;  // of those served
  std::map<std::string, std::size_t> unsettled;              // of those served, how many records each holds that holds more than one
  std::map<std::string, uint64_t> held;                      // key to its bytes and its records'
  uint64_t bytes = 0;                                        // the sum of `held`

  // `value` is what the key holds, none for absent. Expiry is the caller's.
  void set(const std::string& key, const std::optional<Register>& value) {
    served.erase(key);
    refused.erase(key);
    digests.erase(key);
    unsettled.erase(key);
    if (const auto was = held.find(key); was != held.end()) {
      bytes -= was->second;
      held.erase(was);
    }
    if (!value || (value->tombstone && value->siblings.empty())) return;
    const uint64_t size = key.size() + bytes_held(*value);
    held.emplace(key, size);
    bytes += size;
    if (!is_tenant_id(key)) {
      refused.emplace(key, "the key is not a tenant id");
      return;
    }
    // Aonbharr removes no tenant's record, so another did; which of the two stands is not for this node to say.
    if (value->tombstone) {
      refused.emplace(key, "the key holds a removal beside a record");
      return;
    }
    try {
      auto entry = tenant_entry(*value);
      served.emplace(key, std::move(entry.tenant));
      digests.emplace(key, entry.digest);
      if (entry.records > 1) unsettled.emplace(key, entry.records);
    } catch (const BadTenant& bad) {
      refused.emplace(key, bad.what());
    }
  }
};

std::string conflicts_text(const std::vector<HostConflict>& conflicts) {
  std::string out;
  for (const auto& conflict : conflicts) {
    if (!out.empty()) out += "; ";
    out += conflict.host + " claimed by";
    for (const auto& tenant : conflict.tenants) out += " " + tenant;
  }
  return out.empty() ? "none" : out;
}

}  // namespace

// Everything below but the guarded members runs on `strand`. Completions hold the core weakly, so
// one that lands after the loader is gone does nothing.
struct TenantLoader::Core : std::enable_shared_from_this<Core> {
  Core(dagda::Context& context, asio::any_io_executor executor, const dannan::contract::TimeSource& source, dannan::status::ScopedLogger logger,
       TenantLoaderOptions given, Observer tell)
      : store(context),
        strand(asio::make_strand(std::move(executor))),
        time(source),
        log(std::move(logger)),
        options(std::move(given)),
        observer(std::move(tell)) {}

  dagda::Context& store;
  const asio::strand<asio::any_io_executor> strand;
  const dannan::contract::TimeSource& time;
  const dannan::status::ScopedLogger log;
  const TenantLoaderOptions options;
  const Observer observer;
  dannan::contract::Published<Tenants> published;

  mutable dannan::contract::Mutex mutex;
  LoaderState state_now DANNAN_GUARDED_BY(mutex);
  bool stopped DANNAN_GUARDED_BY(mutex) = false;
  std::optional<std::pair<dagda::heads::SpaceId, uint64_t>> watch DANNAN_GUARDED_BY(mutex);
  std::shared_ptr<dannan::contract::TimeWait> wait DANNAN_GUARDED_BY(mutex);

  // On the strand.
  std::optional<dagda::heads::SpaceId> space;
  bool watching = false;
  bool busy = false;      // a call or a retry wait is outstanding
  HeadIdentity examined;  // the newest head loaded or found over the bound
  HeadIdentity target;    // the newest head a notice named
  bool whole = true;      // the next pass is a whole load, not a catch-up
  bool over = false;      // `examined` passed the bound: nothing more until a later head
  dannan::sched::RetryState retry;
  Records loaded;  // the records of the snapshot in force
  std::vector<HostConflict> conflicts;

  bool is_stopped() const {
    dannan::contract::Lock lock(mutex);
    return stopped;
  }

  void set_state(LoaderPhase phase, std::string why = {}) {
    LoaderState next{phase, retry.consecutive_failures(), std::move(why)};
    {
      dannan::contract::Lock lock(mutex);
      if (stopped || state_now == next) return;
      state_now = next;
    }
    observer(next, published.handle());
  }

  // Wraps a completion so it runs on the strand only while the loader stands.
  template <class Fn>
  auto guarded(Fn fn) {
    return [weak = weak_from_this(), fn = std::move(fn)](auto result) mutable {
      const auto core = weak.lock();
      if (!core || core->is_stopped()) return;
      fn(*core, std::move(result));
    };
  }

  // The one place work starts: the next step, or nothing while one is outstanding.
  void advance() {
    if (busy || is_stopped()) return;
    if (!space) return open();
    if (!watching) return place_watch();
    // Law 4: over the bound, no timer; only a later head is looked at.
    const bool later = target.generation > examined.generation;
    if (over && !later) return;
    over = false;
    if (whole) return load();
    if (later) return catch_up(target);
    set_state(LoaderPhase::loaded);
  }

  void open() {
    busy = true;
    set_state(LoaderPhase::opening);
    store.registers().open(tenants_space, tenants_options(), options.deadline, strand, guarded([](Core& core, dagda::SpaceOpened opened) {
                             core.busy = false;
                             if (!opened.opened && !is_open_here(core.store, opened.space, core.strand))
                               return core.failed("opening " + std::string(tenants_space) + ": " + opened.why);
                             if (opened.adverts_refused) core.log.warn("an advert of " + std::string(tenants_space) + " was refused: " + opened.adverts_why);
                             core.space = opened.space;
                             core.advance();
                           }));
  }

  void place_watch() {
    const auto placed = store.heads().watch(*space, strand, guarded([](Core& core, dagda::heads::HeadMoved moved) { core.noticed(moved); }));
    if (!placed.watching) return failed("watching " + std::string(tenants_space) + ": " + placed.why);
    {
      dannan::contract::Lock lock(mutex);
      if (!stopped) {
        watch = std::make_pair(*space, placed.token);
        watching = true;
      }
    }
    if (!watching) return store.heads().unwatch(*space, placed.token);
    advance();
  }

  void noticed(const dagda::heads::HeadMoved& moved) {
    if (moved.after.generation <= target.generation) return;
    target = moved.after;
    advance();
  }

  // A whole load: a converged read, then every page at the head the first page names.
  void load() {
    busy = true;
    set_state(LoaderPhase::loading);
    store.heads().read(*space, dagda::HeadRead::converged, options.deadline, strand, guarded([](Core& core, dagda::HeadReadEvidence read) {
      if (!read.finished) {
        core.busy = false;
        return core.failed("reading " + std::string(tenants_space) + "'s head: " + read.why);
      }
      // Nothing was ever written: an empty set, at generation 0.
      if (!read.view) return core.loaded_whole(HeadIdentity{}, Records{});
      core.page(std::nullopt, {}, std::make_shared<Records>());
    }));
  }

  void page(std::optional<HeadIdentity> at, dannan::sched::Cursor<std::string> from, std::shared_ptr<Records> into) {
    auto done = guarded([at, into](Core& core, dagda::RegisterList listed) {
      if (!listed.finished) {
        core.busy = false;
        return core.failed("listing " + std::string(tenants_space) + ": " + listed.why);
      }
      const auto now_ns = core.store.registers().now();
      for (auto& [key, value] : listed.page.items) {
        if (value.expires_ns && *value.expires_ns <= now_ns) continue;
        into->set(key, value);
        if (into->bytes > core.options.tenants_bytes) return core.over_bound(at.value_or(listed.at));
      }
      if (!listed.page.complete()) return core.page(at.value_or(listed.at), listed.page.next, into);
      core.loaded_whole(at.value_or(listed.at), std::move(*into));
    });
    if (at)
      store.registers().list_at(*space, *at, "", std::move(from), options.page_operations, options.deadline, strand, std::move(done));
    else
      store.registers().list(*space, "", std::move(from), options.page_operations, options.deadline, strand, std::move(done));
  }

  void loaded_whole(HeadIdentity at, Records records) {
    whole = false;
    publish(at, std::move(records));
  }

  // The changes from the snapshot in force to `to`, applied to a copy published whole.
  void catch_up(HeadIdentity to) {
    busy = true;
    changes(examined_published(), to, {}, std::make_shared<Records>(loaded));
  }

  // The head of the snapshot in force: a catch-up starts there even when a later head was found
  // over the bound, as only the snapshot's records are held.
  HeadIdentity examined_published() const {
    const auto now = published.handle();
    return now ? now->at : HeadIdentity{};
  }

  void changes(HeadIdentity before, HeadIdentity to, dannan::sched::Cursor<std::string> from, std::shared_ptr<Records> into) {
    store.registers().changed(*space, before, to, "", std::move(from), options.page_operations, options.deadline, strand,
                              guarded([before, to, into](Core& core, dagda::RegisterChanges changed) {
                                if (!changed.finished) {
                                  // Discipline 1: what cannot be caught up is loaded again whole.
                                  core.log.info("catching up " + std::string(tenants_space) + " failed (" + changed.why + "); loading it again");
                                  core.busy = false;
                                  core.whole = true;
                                  return core.advance();
                                }
                                const auto now_ns = core.store.registers().now();
                                for (auto& change : changed.page.items) {
                                  if (change.after && change.after->expires_ns && *change.after->expires_ns <= now_ns) change.after.reset();
                                  into->set(change.key, change.after);
                                }
                                if (!changed.page.complete()) return core.changes(before, to, changed.page.next, into);
                                if (into->bytes > core.options.tenants_bytes) return core.over_bound(to);
                                core.publish(to, std::move(*into));
                              }));
  }

  void over_bound(HeadIdentity at) {
    busy = false;
    over = true;
    examined = at;
    const auto why = std::string(tenants_space) + " holds more than tenants.bytes (" + std::to_string(options.tenants_bytes) + ") bytes at generation " +
                     std::to_string(at.generation);
    log.error(why + "; the earlier snapshot stays in force");
    succeeded();
    set_state(LoaderPhase::over_bound, why);
    advance();
  }

  void publish(HeadIdentity at, Records records) {
    busy = false;
    examined = at;
    for (const auto& [key, why] : records.refused) {
      const auto before = loaded.refused.find(key);
      if (before == loaded.refused.end() || before->second != why) log.warn("refused tenant register " + key + ": " + why);
    }
    for (const auto& [id, count] : records.unsettled) {
      const auto before = loaded.unsettled.find(id);
      if (before == loaded.unsettled.end() || before->second != count)
        log.warn("the tenant " + id + " holds " + std::to_string(count) +
                 " records, written on the two sides of a split: a change to it settles them, and until then it is served with only the upload keys all of "
                 "them hold");
    }
    auto snapshot = std::make_shared<Tenants>();
    snapshot->at = at;
    snapshot->records = records.served;
    snapshot->digests = records.digests;
    for (const auto& [id, count] : records.unsettled) snapshot->unsettled.push_back({id, count});
    snapshot->hosts = HostTable(records.served);
    for (const auto& [key, why] : records.refused) snapshot->refused.push_back({key, why});
    if (snapshot->hosts.conflicts() != conflicts) {
      conflicts = snapshot->hosts.conflicts();
      log.warn("hosts claimed by more than one tenant, served by none: " + conflicts_text(conflicts));
    }
    loaded = std::move(records);
    published.publish(std::shared_ptr<const Tenants>(std::move(snapshot)));
    succeeded();
    {
      dannan::contract::Lock lock(mutex);
      if (stopped) return;
      state_now = LoaderState{LoaderPhase::loaded, 0, ""};
    }
    observer(LoaderState{LoaderPhase::loaded, 0, ""}, published.handle());
    advance();
  }

  void succeeded() {
    if (retry.consecutive_failures() > 0)
      log.info(std::string(tenants_space) + " loaded again after " + std::to_string(retry.consecutive_failures()) + " failures");
    retry.succeeded();
  }

  // Discipline 2: the one work-item policy, waited on the injected time. The snapshot in force
  // stays.
  void failed(std::string why) {
    if (retry.consecutive_failures() == 0) log.warn(why + "; the snapshot in force stays, retrying");
    const auto now = time.now();
    const auto delay = retry.failed(options.retry, now).value_or(options.retry.max_backoff);
    busy = true;
    set_state(LoaderPhase::retrying, std::move(why));
    auto armed = dannan::contract::TimeWait::start(strand, time, now + delay, [weak = weak_from_this()] {
      const auto core = weak.lock();
      if (!core || core->is_stopped()) return;
      core->busy = false;
      core->advance();
    });
    dannan::contract::Lock lock(mutex);
    if (stopped)
      armed->cancel();
    else
      wait = std::move(armed);
  }
};

TenantLoader::TenantLoader(dagda::Context& store, boost::asio::any_io_executor executor, const dannan::contract::TimeSource& time,
                           dannan::status::ScopedLogger log, TenantLoaderOptions options, Observer observer)
    : _core(std::make_shared<Core>(store, std::move(executor), time, std::move(log), std::move(options), std::move(observer))) {}

TenantLoader::~TenantLoader() { stop(); }

void TenantLoader::start() {
  asio::post(_core->strand, [weak = std::weak_ptr<Core>(_core)] {
    if (const auto core = weak.lock()) core->advance();
  });
}

void TenantLoader::stop() {
  std::optional<std::pair<dagda::heads::SpaceId, uint64_t>> watch;
  std::shared_ptr<dannan::contract::TimeWait> wait;
  {
    dannan::contract::Lock lock(_core->mutex);
    if (_core->stopped) return;
    _core->stopped = true;
    _core->state_now = LoaderState{};
    watch = std::exchange(_core->watch, std::nullopt);
    wait = std::move(_core->wait);
  }
  if (watch) _core->store.heads().unwatch(watch->first, watch->second);
  if (wait) wait->cancel();
}

std::shared_ptr<const Tenants> TenantLoader::current() const { return _core->published.handle(); }

LoaderState TenantLoader::state() const {
  dannan::contract::Lock lock(_core->mutex);
  return _core->state_now;
}

}  // namespace aonbharr::names
