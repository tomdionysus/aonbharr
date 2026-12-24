//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/namespace.h"

#include <algorithm>
#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <deque>
#include <span>
#include <utility>

#include "aonbharr/names/adopt.h"
#include "aonbharr/names/route.h"
#include "dannan/contract/published.h"
#include "dannan/contract/thread_safety.h"
#include "dannan/contract/time_wait.h"

namespace aonbharr::names {

namespace {

namespace asio = boost::asio;
using dagda::heads::HeadIdentity;
using dagda::heads::Register;
using dagda::heads::RegisterOp;
using dagda::heads::SpaceId;
using dagda::store::ObjectId;

constexpr const char* stopping = "the namespace is stopped";
constexpr const char* not_open = "the tenant's paths are not open on this node";
constexpr const char* too_late = "the deadline passed";
// Of one put, while others write its path between its read and its commit.
constexpr std::size_t commits_max = 3;

// The objects an entry names, in the order its register names them. Throws BadEntry for an id that
// is not Dagda's width.
std::vector<ObjectId> objects_of(const Entry& entry) {
  std::vector<ObjectId> out;
  const auto add = [&out](const Representation& object) {
    ObjectId id{};
    if (object.id.size() != id.bytes.size())
      throw BadEntry("an object id of " + std::to_string(object.id.size()) + " bytes where Dagda's has " + std::to_string(id.bytes.size()));
    std::copy(object.id.begin(), object.id.end(), id.bytes.begin());
    out.push_back(id);
  };
  add(entry.content);
  if (entry.gzip) add(*entry.gzip);
  return out;
}

bool live(const std::optional<Register>& value, int64_t now_ns) { return value && !value->tombstone && (!value->expires_ns || *value->expires_ns > now_ns); }

// What a lookup needs of a readable space, published so no lookup waits on the strand.
struct Readable {
  SpaceId space;
  std::shared_ptr<const ReadRules> rules;
};
using ReadableSpaces = std::map<std::string, Readable>;  // by tenant id

// One tenant's space. Kept for the life of the namespace once made, as a space opens once on a node
// and is never closed: a tenant that goes and comes back finds it.
struct Space {
  std::string id;
  std::string name;
  std::optional<SpaceId> space;
  bool followed = false;  // the tenant is there
  std::shared_ptr<const ReadRules> rules;
  uint64_t entries_max = 0;

  bool open_running = false;  // an open is outstanding, followed or not
  bool busy = false;          // a call or a retry wait is outstanding
  bool turn = false;          // it holds one of the opening_max
  uint64_t epoch = 0;         // moves when the tenant goes: what was outstanding no longer counts
  bool watching = false;
  bool whole = true;  // the next count is a whole one
  HeadIdentity counted;
  HeadIdentity target;  // the newest head a notice named
  uint64_t count = 0;

  // New paths admitted and not yet counted: those whose commit is outstanding, and the generations
  // of those committed at heads not yet counted.
  std::size_t admitted = 0;
  std::vector<uint64_t> landed;

  dannan::sched::RetryState retry;
  SpaceState state;
};

}  // namespace

std::string paths_space(const std::string& tenant) { return "aonbharr.paths." + tenant; }

Entry entry_of(const Register& value) {
  auto entry = decode_entry(std::span<const uint8_t>(value.value.data(), value.value.size()));
  if (value.refs != objects_of(entry)) throw BadEntry("the register does not name exactly its entry's objects");
  return entry;
}

// The spaces and everything of theirs are touched only on `strand`; the two snapshots and the
// guarded members by any thread. An operation's completions hold the core, so each is answered
// whatever becomes of the namespace; a space's own hold it weakly and do nothing once it is
// stopped.
struct Namespace::Core : std::enable_shared_from_this<Core> {
  using TimePoint = dannan::contract::TimePoint;

  Core(dagda::Context& context, asio::any_io_executor executor, const dannan::contract::TimeSource& source, dannan::status::ScopedLogger logger,
       NamespaceOptions given, Observer told_of)
      : store(context),
        strand(asio::make_strand(std::move(executor))),
        time(source),
        log(std::move(logger)),
        options(std::move(given)),
        observer(std::move(told_of)) {
    readable.publish(std::make_shared<const ReadableSpaces>());
    told.publish(std::make_shared<const std::map<std::string, SpaceState>>());
  }

  dagda::Context& store;
  const asio::strand<asio::any_io_executor> strand;
  const dannan::contract::TimeSource& time;
  const dannan::status::ScopedLogger log;
  const NamespaceOptions options;
  const Observer observer;
  dannan::contract::Published<ReadableSpaces> readable;
  dannan::contract::Published<std::map<std::string, SpaceState>> told;

  mutable dannan::contract::Mutex mutex;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;
  std::map<std::string, std::pair<SpaceId, uint64_t>> watches DANNAN_GUARDED_BY(mutex);               // by tenant id
  std::map<std::string, std::shared_ptr<dannan::contract::TimeWait>> waits DANNAN_GUARDED_BY(mutex);  // by tenant id

  // On the strand.
  std::map<std::string, std::shared_ptr<Space>> spaces;  // by tenant id, those no longer followed too
  std::size_t turns = 0;                                 // spaces opening or counting whole
  std::deque<std::shared_ptr<Space>> queue;              // those waiting for a turn

  bool is_stopped() const {
    dannan::contract::Lock lock(mutex);
    return stopped;
  }

  // What is left of an operation's deadline; none once it has passed.
  std::optional<std::chrono::milliseconds> left(TimePoint until) const {
    const auto rest = std::chrono::duration_cast<std::chrono::milliseconds>(until - time.now());
    if (rest <= std::chrono::milliseconds::zero()) return std::nullopt;
    return rest;
  }

  // --- The spaces -----------------------------------------------------------------------------

  // Wraps a completion of a space's own work: it runs only while the namespace stands and the
  // tenant has not gone since.
  template <class Fn>
  auto guarded(const std::shared_ptr<Space>& space, Fn fn) {
    return [weak = weak_from_this(), space, epoch = space->epoch, fn = std::move(fn)](auto result) mutable {
      const auto core = weak.lock();
      if (!core || core->is_stopped() || space->epoch != epoch) return;
      fn(*core, std::move(result));
    };
  }

  void follow(const Tenants& tenants) {
    for (const auto& [id, space] : spaces)
      if (space->followed && !tenants.records.contains(id)) let_go(*space);
    std::vector<std::shared_ptr<Space>> fresh;
    for (const auto& [id, tenant] : tenants.records) {
      auto& space = spaces[id];
      if (!space) {
        space = std::make_shared<Space>();
        space->id = id;
        space->name = paths_space(id);
      }
      space->rules = std::make_shared<const ReadRules>(rules_of(tenant));
      space->entries_max = tenant.entries_max;
      if (space->followed) continue;
      space->followed = true;
      space->state = SpaceState{};
      fresh.push_back(space);
    }
    publish_readable();
    publish_states();
    for (const auto& space : fresh) advance(space);
  }

  // The tenant has gone: nothing more is served or counted. The space stays open on the node and
  // its id is kept, as Dagda closes none and opens it once.
  void let_go(Space& space) {
    space.followed = false;
    ++space.epoch;
    space.busy = false;
    space.watching = false;
    space.whole = true;
    space.counted = space.target = HeadIdentity{};
    space.count = 0;
    space.admitted = 0;
    space.landed.clear();
    space.retry = {};
    give_up_turn(space);
    std::optional<std::pair<SpaceId, uint64_t>> watch;
    std::shared_ptr<dannan::contract::TimeWait> wait;
    {
      dannan::contract::Lock lock(mutex);
      if (const auto found = watches.find(space.id); found != watches.end()) {
        watch = found->second;
        watches.erase(found);
      }
      if (const auto found = waits.find(space.id); found != waits.end()) {
        wait = std::move(found->second);
        waits.erase(found);
      }
    }
    if (watch) store.heads().unwatch(watch->first, watch->second);
    if (wait) wait->cancel();
  }

  // The one place a space's work starts: its next step, or nothing while one is outstanding.
  void advance(const std::shared_ptr<Space>& space) {
    if (!space->followed || space->busy || space->open_running || is_stopped()) return;
    if (space->whole && !take_turn(space)) return;
    if (!space->space) return open(space);
    if (!space->watching) return place_watch(space);
    if (space->whole) return read_head(space);
    if (space->target.generation > space->counted.generation) return catch_up(space);
  }

  // Law 4: whole counts and opens are the costly work, so only opening_max run at once.
  bool take_turn(const std::shared_ptr<Space>& space) {
    if (space->turn) return true;
    if (turns >= options.opening_max) {
      if (std::find(queue.begin(), queue.end(), space) == queue.end()) queue.push_back(space);
      return false;
    }
    ++turns;
    space->turn = true;
    return true;
  }

  void give_up_turn(Space& space) {
    if (!space.turn) return;
    space.turn = false;
    --turns;
    // Posted, so a step that gives its turn up ends before another's begins.
    asio::post(strand, [weak = weak_from_this()] {
      const auto core = weak.lock();
      if (!core || core->is_stopped()) return;
      while (core->turns < core->options.opening_max && !core->queue.empty()) {
        const auto next = core->queue.front();
        core->queue.pop_front();
        core->advance(next);
      }
    });
  }

  void set_phase(Space& space, SpacePhase phase) {
    if (space.state.phase == phase) return;
    space.state.phase = phase;
    publish_states();
  }

  // An open is never guarded by the epoch: the space it opens is open for good.
  void open(const std::shared_ptr<Space>& space) {
    space->open_running = true;
    set_phase(*space, SpacePhase::opening);
    store.registers().open(space->name, paths_options(), options.deadline, strand, [weak = weak_from_this(), space](dagda::SpaceOpened opened) {
      const auto core = weak.lock();
      if (!core || core->is_stopped()) return;
      space->open_running = false;
      // A refused open may be of a space open here already (an earlier open
      // that landed past its deadline): the watch, placed only on an open
      // space, tells.
      if (opened.opened || is_open_here(core->store, opened.space, core->strand)) space->space = opened.space;
      if (!space->followed) return;
      if (!space->space) return core->failed(space, "opening " + space->name + ": " + opened.why);
      core->advance(space);
    });
  }

  void place_watch(const std::shared_ptr<Space>& space) {
    const auto placed = store.heads().watch(*space->space, strand, guarded(space, [space](Core& core, dagda::heads::HeadMoved moved) {
      if (moved.after.generation <= space->target.generation) return;
      space->target = moved.after;
      core.advance(space);
    }));
    if (!placed.watching) return failed(space, "watching " + space->name + ": " + placed.why);
    {
      dannan::contract::Lock lock(mutex);
      if (!stopped) {
        watches.insert_or_assign(space->id, std::make_pair(*space->space, placed.token));
        space->watching = true;
      }
    }
    if (!space->watching) return store.heads().unwatch(*space->space, placed.token);
    advance(space);
  }

  // A whole count: a converged read, after which the space can be read here, then every page at the
  // head the first page names.
  void read_head(const std::shared_ptr<Space>& space) {
    space->busy = true;
    if (!space->state.readable) set_phase(*space, SpacePhase::opening);
    store.heads().read(*space->space, dagda::HeadRead::converged, options.deadline, strand, guarded(space, [space](Core& core, dagda::HeadReadEvidence read) {
      if (!read.finished) {
        space->busy = false;
        return core.failed(space, "reading " + space->name + "'s head: " + read.why);
      }
      if (!space->state.readable) {
        space->state.readable = true;
        core.publish_readable();
      }
      core.set_phase(*space, SpacePhase::counting);
      // Nothing was ever written: no paths, at generation 0.
      if (!read.view) return core.counted(space, HeadIdentity{}, 0);
      core.count_page(space, std::nullopt, {}, 0);
    }));
  }

  void count_page(const std::shared_ptr<Space>& space, std::optional<HeadIdentity> at, dannan::sched::Cursor<std::string> from, uint64_t so_far) {
    auto done = guarded(space, [space, at, so_far](Core& core, dagda::RegisterList listed) {
      if (!listed.finished) {
        space->busy = false;
        return core.failed(space, "counting " + space->name + ": " + listed.why);
      }
      const auto now = core.store.registers().now();
      auto sum = so_far;
      for (const auto& [key, value] : listed.page.items)
        if (live(value, now)) ++sum;
      const auto head = at.value_or(listed.at);
      if (!listed.page.complete()) return core.count_page(space, head, listed.page.next, sum);
      core.counted(space, head, sum);
    });
    if (at)
      store.registers().list_at(*space->space, *at, "", std::move(from), options.page_operations, options.deadline, strand, std::move(done));
    else
      store.registers().list(*space->space, "", std::move(from), options.page_operations, options.deadline, strand, std::move(done));
  }

  // The head has moved. A register read answers from the view the last head read left, so the view
  // is moved first, by a read of this node's own head that asks no peer; then the changes are
  // counted.
  void catch_up(const std::shared_ptr<Space>& space) {
    space->busy = true;
    const auto to = space->target;
    store.heads().read(*space->space, dagda::HeadRead::local, options.deadline, strand, guarded(space, [space, to](Core& core, dagda::HeadReadEvidence read) {
      if (!read.finished) {
        space->busy = false;
        return core.failed(space, "reading " + space->name + "'s head: " + read.why);
      }
      core.count_changes(space, to, {}, static_cast<int64_t>(space->count));
    }));
  }

  void count_changes(const std::shared_ptr<Space>& space, HeadIdentity to, dannan::sched::Cursor<std::string> from, int64_t so_far) {
    store.registers().changed(*space->space, space->counted, to, "", std::move(from), options.page_operations, options.deadline, strand,
                              guarded(space, [space, to, so_far](Core& core, dagda::RegisterChanges changed) {
                                if (!changed.finished) {
                                  // Discipline 1: what cannot be caught up is counted again whole.
                                  core.log.info("catching up " + space->name + " failed (" + changed.why + "); counting it again");
                                  space->busy = false;
                                  space->whole = true;
                                  return core.advance(space);
                                }
                                const auto now = core.store.registers().now();
                                auto sum = so_far;
                                for (const auto& change : changed.page.items) sum += int64_t{live(change.after, now)} - int64_t{live(change.before, now)};
                                if (!changed.page.complete()) return core.count_changes(space, to, changed.page.next, sum);
                                core.counted(space, to, static_cast<uint64_t>(std::max<int64_t>(sum, 0)));
                              }));
  }

  void counted(const std::shared_ptr<Space>& space, HeadIdentity at, uint64_t count) {
    space->busy = false;
    space->whole = false;
    space->counted = at;
    space->count = count;
    std::erase_if(space->landed, [&](uint64_t generation) { return generation <= at.generation; });
    if (space->retry.consecutive_failures() > 0)
      log.info(space->name + " is followed again after " + std::to_string(space->retry.consecutive_failures()) + " failures");
    space->retry.succeeded();
    space->state = SpaceState{SpacePhase::serving, true, true, count, 0, ""};
    publish_states();
    give_up_turn(*space);
    advance(space);
  }

  // Discipline 2: the one work-item policy, waited on the injected time. A space already readable
  // stays so. The turn is given up, so a space that fails holds no other back.
  void failed(const std::shared_ptr<Space>& space, std::string why) {
    if (space->retry.consecutive_failures() == 0) log.warn(why + "; retrying");
    const auto now = time.now();
    const auto delay = space->retry.failed(options.retry, now).value_or(options.retry.max_backoff);
    space->busy = true;
    space->state.phase = SpacePhase::retrying;
    space->state.failures = space->retry.consecutive_failures();
    space->state.why = std::move(why);
    publish_states();
    give_up_turn(*space);
    auto armed = dannan::contract::TimeWait::start(strand, time, now + delay, [weak = weak_from_this(), space, epoch = space->epoch] {
      const auto core = weak.lock();
      if (!core || core->is_stopped() || space->epoch != epoch) return;
      space->busy = false;
      core->advance(space);
    });
    dannan::contract::Lock lock(mutex);
    if (stopped)
      armed->cancel();
    else
      waits.insert_or_assign(space->id, std::move(armed));
  }

  void publish_readable() {
    ReadableSpaces next;
    for (const auto& [id, space] : spaces)
      if (space->followed && space->state.readable) next.emplace(id, Readable{*space->space, space->rules});
    readable.publish(std::make_shared<const ReadableSpaces>(std::move(next)));
  }

  void publish_states() {
    std::map<std::string, SpaceState> next;
    for (const auto& [id, space] : spaces)
      if (space->followed) next.emplace(id, space->state);
    const auto states = std::make_shared<const std::map<std::string, SpaceState>>(std::move(next));
    told.publish(states);
    if (observer && !is_stopped()) observer(*states);
  }

  // --- Lookups and listings ---------------------------------------------------------------------

  std::optional<Readable> find_readable(const std::string& tenant, std::string& why) const {
    if (is_stopped()) {
      why = stopping;
      return std::nullopt;
    }
    const auto all = readable.handle();
    const auto found = all->find(tenant);
    if (found == all->end()) {
      why = not_open;
      return std::nullopt;
    }
    return found->second;
  }

  // One GET or HEAD: the plan's first key, then on each miss the next it has.
  enum class Step : uint8_t { first, second, fallback };
  struct Lookups {
    SpaceId space;
    std::string path;
    ReadPlan plan;
    TimePoint until;
    asio::any_io_executor executor;
    std::function<void(Lookup)> done;
  };

  void look_up(std::shared_ptr<Lookups> asked, Step step) {
    const auto answer = [&](std::string why) {
      Lookup out;
      out.why = std::move(why);
      asio::post(asked->executor, [asked, out = std::move(out)]() mutable { asked->done(std::move(out)); });
    };
    if (is_stopped()) return answer(stopping);
    const auto rest = left(asked->until);
    if (!rest) return answer(too_late);
    const auto& plan = asked->plan;
    const auto& key = step == Step::first ? plan.first : step == Step::second ? *plan.second : *plan.fallback;
    store.registers().get(asked->space, key, *rest, asked->executor, [core = shared_from_this(), asked, step, key](dagda::RegisterRead read) {
      Lookup out;
      out.key = key;
      if (!read.finished) {
        out.why = std::move(read.why);
        return asked->done(std::move(out));
      }
      if (!read.value || read.value->tombstone) {
        if (step == Step::first && asked->plan.second) return core->look_up(asked, Step::second);
        if (step != Step::fallback && asked->plan.fallback) return core->look_up(asked, Step::fallback);
        out.outcome = LookupOutcome::absent;
        out.key = asked->path;
        return asked->done(std::move(out));
      }
      out.version = read.value->version();
      try {
        out.entry = entry_of(*read.value);
        out.outcome = step == Step::second && asked->plan.second_redirects ? LookupOutcome::redirect : LookupOutcome::found;
      } catch (const BadEntry& bad) {
        out.outcome = LookupOutcome::refused;
        out.why = bad.what();
      }
      asked->done(std::move(out));
    });
  }

  // --- Writes -----------------------------------------------------------------------------------

  struct Write {
    std::string tenant;
    RegisterOp op;
    UploadId upload{};             // a put's
    std::optional<PathBase> base;  // the first try's, for a put made again
    std::size_t commits = 0;       // tried, each but the last refused by another's write
    TimePoint until;
    asio::any_io_executor executor;
    std::function<void(PathWrite)> done;
  };

  static void answer(const std::shared_ptr<Write>& write, PathWrite out) {
    asio::post(write->executor, [write, out = std::move(out)]() mutable { write->done(std::move(out)); });
  }
  static void refuse(const std::shared_ptr<Write>& write, WriteOutcome outcome, std::string why) {
    PathWrite out;
    out.outcome = outcome;
    out.why = std::move(why);
    answer(write, std::move(out));
  }

  // On the strand, where the count is. A put reads its path first: a path already live takes no
  // place, and a new one takes it before its commit, so puts at once through this node cannot pass
  // the bound together. Its commit is conditioned on what was read, so what it was counted as is so.
  //
  // A put made again has to know whether its first try landed. Dagda runs a space's work in order and
  // begins none that was answered late, so the head read here is past that try, and the view is moved
  // to it: a register read alone answers from the view the last head read left.
  void write(const std::shared_ptr<Write>& asked) {
    if (is_stopped()) return refuse(asked, WriteOutcome::unavailable, stopping);
    const auto found = spaces.find(asked->tenant);
    if (found == spaces.end() || !found->second->followed || !found->second->state.readable) return refuse(asked, WriteOutcome::unavailable, not_open);
    const auto space = found->second;
    if (asked->op.kind == RegisterOp::Kind::remove) return commit(space, asked, Path::removed, std::nullopt);
    if (!space->state.writable) return refuse(asked, WriteOutcome::unavailable, "the tenant's paths are still being counted");
    if (!asked->base) return read_path(space, asked);
    const auto rest = left(asked->until);
    if (!rest) return refuse(asked, WriteOutcome::unavailable, too_late);
    store.heads().read(*space->space, dagda::HeadRead::local, *rest, strand, [core = shared_from_this(), space, asked](dagda::HeadReadEvidence read) {
      if (!read.finished) return refuse(asked, WriteOutcome::unavailable, std::move(read.why));
      core->read_path(space, asked);
    });
  }

  // A removed path's tombstone is asked for too: to a put made again it is a DELETE come between.
  void read_path(const std::shared_ptr<Space>& space, const std::shared_ptr<Write>& asked) {
    const auto rest = left(asked->until);
    if (!rest) return refuse(asked, WriteOutcome::unavailable, too_late);
    store.registers().get_register(*space->space, asked->op.key, *rest, strand,
                                   [core = shared_from_this(), space, asked, epoch = space->epoch](dagda::RegisterRead read) {
                                     if (!read.finished) return refuse(asked, WriteOutcome::unavailable, std::move(read.why));
                                     core->put_over(space, asked, epoch, read.value);
                                   });
  }

  // The put, over what its path holds.
  void put_over(const std::shared_ptr<Space>& space, const std::shared_ptr<Write>& asked, uint64_t epoch, const std::optional<Register>& held) {
    if (is_stopped()) return refuse(asked, WriteOutcome::unavailable, stopping);
    if (space->epoch != epoch) return refuse(asked, WriteOutcome::unavailable, not_open);
    PathBase base;
    base.live = held && !held->tombstone;
    if (held) base.version = held->version();
    if (asked->base && asked->base->version != base.version) return settle(space, asked, held);
    if (!base.live && space->count + space->admitted + space->landed.size() >= space->entries_max)
      return refuse(asked, WriteOutcome::full, "the tenant holds its " + std::to_string(space->entries_max) + " paths");
    asked->op.expect = base.version ? dagda::heads::RegisterExpect::at(*base.version) : dagda::heads::RegisterExpect::absent();
    commit(space, asked, base.live ? Path::replaced : Path::added, base);
  }

  // A put made again finds its path written since its first try: by that try, or by another. A record
  // of its own may be one too few members took, so what is held is written again as it is: a commit that
  // finishes carries the earlier one to a majority with it.
  void settle(const std::shared_ptr<Space>& space, const std::shared_ptr<Write>& asked, const std::optional<Register>& held) {
    if (!held || held->tombstone || !is_of(asked->upload, *held))
      return refuse(asked, WriteOutcome::unavailable, "the path was written by another after this upload's first try");
    asked->op.value = held->value;
    asked->op.refs = held->refs;
    asked->op.expect = dagda::heads::RegisterExpect::at(held->version());
    commit(space, asked, Path::confirmed, asked->base);
  }
  static bool is_of(const UploadId& upload, const Register& held) {
    try {
      return entry_of(held).upload == upload;
    } catch (const BadEntry&) {
      return false;
    }
  }

  // What a write does to its path, as the read before it found it.
  enum class Path : uint8_t { added, replaced, removed, confirmed };  // confirmed: this put's own record, written again

  // Why a commit did not finish, with how many members hold it where it is short of a majority, and
  // those that cannot read the space's form where that refused it. Empty for one that finished.
  static std::string why_unfinished(const dagda::RegisterEvidence& made) {
    if (made.mutation.finished) return {};
    std::string out = made.mutation.why;
    if (made.mutation.short_of_majority)
      out += "; it was seen on " + std::to_string(made.mutation.held) + " of " + std::to_string(made.mutation.members) + " members, and " +
             std::to_string(made.mutation.needed) + " are needed";
    for (const auto& member : made.form_not_read) out += "; " + dannan::identity::to_string(member) + " cannot read this space's form";
    return out;
  }

  void commit(const std::shared_ptr<Space>& space, const std::shared_ptr<Write>& asked, Path does, std::optional<PathBase> base) {
    const bool takes_place = does == Path::added;
    const auto rest = left(asked->until);
    if (!rest) return refuse(asked, WriteOutcome::unavailable, too_late);
    if (takes_place) ++space->admitted;
    ++asked->commits;
    store.registers().commit(*space->space, {asked->op}, *rest, strand,
                             [core = shared_from_this(), space, asked, does, takes_place, base, epoch = space->epoch](dagda::RegisterEvidence made) {
                               if (takes_place && space->epoch == epoch) {
                                 --space->admitted;
                                 // Its place is held until a count takes it in.
                                 if (made.mutation.outcome && made.mutation.outcome->record.generation > space->counted.generation)
                                   space->landed.push_back(made.mutation.outcome->record.generation);
                               }
                               if (made.conflict) {
                                 if (asked->commits < commits_max) return core->put_over(space, asked, epoch, made.found);
                                 return refuse(asked, WriteOutcome::unavailable, "the path was written by others at each of this put's tries");
                               }
                               PathWrite out;
                               out.outcome = made.mutation.finished ? WriteOutcome::committed : WriteOutcome::unfinished;
                               out.replaced = made.mutation.finished && (does == Path::replaced || (does == Path::confirmed && base->live));
                               out.base = base;
                               out.why = why_unfinished(made);
                               if (const auto version = made.written.find(asked->op.key); version != made.written.end()) out.version = version->second;
                               out.evidence = std::move(made.mutation);
                               answer(asked, std::move(out));
                             });
  }

  void begin(Write write) {
    asio::post(strand, [core = shared_from_this(), asked = std::make_shared<Write>(std::move(write))] { core->write(asked); });
  }
};

Namespace::Namespace(dagda::Context& store, asio::any_io_executor executor, const dannan::contract::TimeSource& time, dannan::status::ScopedLogger log,
                     NamespaceOptions options, Observer observer)
    : _core(std::make_shared<Core>(store, std::move(executor), time, std::move(log), std::move(options), std::move(observer))) {}

Namespace::~Namespace() { stop(); }

void Namespace::follow(std::shared_ptr<const Tenants> tenants) {
  if (!tenants) return;
  asio::post(_core->strand, [weak = std::weak_ptr<Core>(_core), tenants = std::move(tenants)] {
    const auto core = weak.lock();
    if (core && !core->is_stopped()) core->follow(*tenants);
  });
}

void Namespace::stop() {
  decltype(_core->watches) watches;
  decltype(_core->waits) waits;
  {
    dannan::contract::Lock lock(_core->mutex);
    if (_core->stopped) return;
    _core->stopped = true;
    watches.swap(_core->watches);
    waits.swap(_core->waits);
  }
  for (const auto& [id, watch] : watches) _core->store.heads().unwatch(watch.first, watch.second);
  for (const auto& [id, wait] : waits) wait->cancel();
}

void Namespace::lookup(const std::string& tenant, const std::string& path, asio::any_io_executor executor, std::function<void(Lookup)> done) {
  std::string why;
  const auto found = _core->find_readable(tenant, why);
  if (!found) {
    Lookup out;
    out.key = path;
    out.why = std::move(why);
    return asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
  }
  auto asked = std::make_shared<Core::Lookups>(
      Core::Lookups{found->space, path, plan_read(path, *found->rules), _core->time.now() + _core->options.deadline, std::move(executor), std::move(done)});
  _core->look_up(std::move(asked), Core::Step::first);
}

void Namespace::put(const std::string& tenant, const std::string& path, const Entry& entry, std::optional<PathBase> base, asio::any_io_executor executor,
                    std::function<void(PathWrite)> done) {
  const auto value = encode(entry);
  auto op = RegisterOp::put(path, dagda::store::Bytes(value.begin(), value.end()), objects_of(entry));
  _core->begin(Core::Write{tenant, std::move(op), entry.upload, base, 0, _core->time.now() + _core->options.deadline, std::move(executor), std::move(done)});
}

void Namespace::remove(const std::string& tenant, const std::string& path, asio::any_io_executor executor, std::function<void(PathWrite)> done) {
  _core->begin(
      Core::Write{tenant, RegisterOp::remove(path), {}, std::nullopt, 0, _core->time.now() + _core->options.deadline, std::move(executor), std::move(done)});
}

void Namespace::list(const std::string& tenant, const std::string& prefix, dannan::sched::Cursor<std::string> from, asio::any_io_executor executor,
                     std::function<void(Listing)> done) {
  std::string why;
  const auto found = _core->find_readable(tenant, why);
  if (!found) {
    Listing out;
    out.why = std::move(why);
    return asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
  }
  _core->store.registers().list(found->space, prefix, std::move(from), _core->options.page_operations, _core->options.deadline, executor,
                                [done = std::move(done)](dagda::RegisterList listed) {
                                  Listing out;
                                  out.finished = listed.finished;
                                  out.why = std::move(listed.why);
                                  out.page.next = std::move(listed.page.next);
                                  out.page.stopped = listed.page.stopped;
                                  for (auto& [path, value] : listed.page.items) {
                                    ListedPath item;
                                    item.path = std::move(path);
                                    item.version = value.version();
                                    try {
                                      item.entry = entry_of(value);
                                    } catch (const BadEntry& bad) {
                                      item.why = bad.what();
                                    }
                                    out.page.items.push_back(std::move(item));
                                  }
                                  done(std::move(out));
                                });
}

std::map<std::string, SpaceState> Namespace::states() const {
  if (_core->is_stopped()) return {};
  return *_core->told.handle();
}

}  // namespace aonbharr::names
