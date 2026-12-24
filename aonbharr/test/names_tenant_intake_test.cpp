//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The daemon's half of `aonbharrd add-tenant`, against the note
// TODO/2026-12-07-namespace-and-entries.md ("The first tenants"): a record left in the node's state
// is written to the tenants' registers; it creates and never replaces; a file goes only once its
// write has committed; what is not a record is left and named, never shown; nothing is polled; a
// failure is tried again by the one policy, 1 s to 60 s apart (discipline 2). And of `set-tenant`'s
// ("A single-page app", "Changing a tenant"): a change alters what it names and nothing else, of the
// record the cluster holds and not of an older one here; made twice it is made once; one left while
// another is made is not lost; the log says what changed and how long it waited, never a value. It is
// made only when every member answers, is said to be made only once every member holds it, and is made
// again only to the record it was begun on. Of two at once neither is lost: the orders in which one
// could be are forced, each held open at the write of a change's base, between its read and its write.
// And of the admin API's writes (TODO/2026-12-14-admin-api.md, "The tenant writes, decided"): a
// request is answered by what becomes of its file; what the members hold refuses it before anything
// is written; a change is made to the record If-Match named and keeps the keys; one write waits for a
// tenant at a time; past its deadline, or at stop, a written request is unknown and its file stays.
// And of "Two records for one tenant" there: what both sides of a split wrote is held until a change
// settles it; a retired tenant stays retired, whichever side retired it and however it is asked.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_change.h"
#include "aonbharr/names/tenant_entry.h"
#include "aonbharr/names/tenant_intake.h"
#include "aonbharr/names/tenant_loader.h"
#include "aonbharr/names/tenant_witness.h"
#include "aonbharr/test/fixtures/tenants_space.h"
#include "dagda/context.h"
#include "dagda/test/fixtures/sim_nodes.h"
#include "dannan/identity/durable_file.h"
#include "dannan/sched/class_gate.h"
#include "dannan/sched/worker_pool.h"
#include "dannan/status/log.h"
#include "dannan/test/fixtures/recording_sink.h"
#include "dannan/test/fixtures/sim/disk.h"
#include "dannan/test/fixtures/stepped_time.h"

namespace aonbharr::names {
namespace {

namespace sim = dannan::test::sim;
using dannan::status::LogLevel;
using std::chrono::milliseconds;
using std::chrono::seconds;

const dannan::storage::Path directory = "/var/lib/aonbharr/tenants.d";
constexpr milliseconds deadline{10000};

Tenant serving(const std::string& host) {
  Tenant tenant;
  tenant.hosts = {host};
  tenant.entries_max = 1000;
  tenant.upload_max = 1 << 20;
  return tenant;
}

std::string record(const Tenant& tenant) {
  const auto bytes = encode(tenant);
  return {bytes.begin(), bytes.end()};
}

std::string record(const TenantChange& change) {
  const auto bytes = encode(change);
  return {bytes.begin(), bytes.end()};
}

TenantChange referrer(const std::string& value) {
  TenantChange change;
  change.headers = {{"referrer-policy", value}};
  return change;
}

// The disk, calling `before_open` with how often a path has been opened to be read, this time included.
class WatchedFiles final : public dannan::storage::FileSystem {
 public:
  using Path = dannan::storage::Path;
  template <class T>
  using Result = dannan::storage::Result<T>;

  explicit WatchedFiles(FileSystem& real) : _real(real) {}
  std::function<void(const Path&, int)> before_open;  // both set before the intake is asked
  std::function<void(const Path&)> before_write;      // of an open to write

  Result<std::unique_ptr<dannan::storage::File>> open(const Path& path, dannan::storage::OpenMode mode) override {
    if (before_open && !mode.write) {
      int times = 0;
      {
        const std::lock_guard lock(_mutex);
        times = ++_opened[path.string()];
      }
      before_open(path, times);
    }
    if (before_write && mode.write) before_write(path);
    return _real.open(path, mode);
  }
  Result<void> rename(const Path& from, const Path& to) override { return _real.rename(from, to); }
  Result<void> link(const Path& from, const Path& to) override { return _real.link(from, to); }
  Result<void> remove(const Path& path) override { return _real.remove(path); }
  Result<std::vector<dannan::storage::Entry>> list(const Path& at) override { return _real.list(at); }
  Result<dannan::storage::Entry> stat(const Path& path) override { return _real.stat(path); }
  Result<void> make_directories(const Path& path, unsigned permissions) override { return _real.make_directories(path, permissions); }
  Result<void> sync_directory(const Path& at) override { return _real.sync_directory(at); }
  Result<void> sync_all(const Path& on) override { return _real.sync_all(on); }
  Result<dannan::storage::Space> space(const Path& on) override { return _real.space(on); }
  Result<std::unique_ptr<dannan::storage::Lock>> lock(const Path& path) override { return _real.lock(path); }

 private:
  FileSystem& _real;
  std::mutex _mutex;
  std::map<std::string, int> _opened;
};

// Holds the thread that comes to it until it is let go.
class Gate {
 public:
  void hold() {
    std::unique_lock lock(_mutex);
    _held = true;
    _changed.wait(lock, [this] { return _open; });
  }
  bool held() {
    const std::lock_guard lock(_mutex);
    return _held;
  }
  void open() {
    const std::lock_guard lock(_mutex);
    _open = true;
    _changed.notify_all();
  }

 private:
  std::mutex _mutex;
  std::condition_variable _changed;
  bool _held = false;
  bool _open = false;
};

// Two simulated stores, a witness on each, and an intake on the first, made but not asked. The registers are read and
// written from the second, as a space is opened once on a node.
class NamesTenantIntake : public ::testing::Test {
 protected:
  explicit NamesTenantIntake(size_t members = 2) : nodes(world, members, faults(), 0, 0, false) {
    auto prepare = nodes.prepare;
    nodes.prepare = [prepare](size_t i, dannan::Node& node) {
      if (prepare) prepare(i, node);
      TenantWitness::add_route(node.context().routes());
    };
    nodes.start_all();
    EXPECT_TRUE(until([&] { return acquainted(); }));
    for (size_t i = 0; i < nodes.size(); ++i) {
      auto& context = nodes.node(i).context();
      witnesses.push_back(std::make_unique<TenantWitness>(stores.api(i), context.nodes(), context.routes(), world.io.get_executor(), deadline));
    }
    dannan::sched::WorkerPoolConfig config;
    config.threads = 3;
    config.schedule = [this](milliseconds after, std::function<void()> task) { world.after(static_cast<uint64_t>(after.count()), std::move(task)); };
    pool = std::make_unique<dannan::sched::WorkerPool>(config, gates, &clock, nullptr, [] { return 0.0; });
    pool->start();
    const auto opened = call<dagda::SpaceOpened>(
        [&](auto executor, auto done) { stores.api(1).registers().open(tenants_space, test::peer_tenants_options(), deadline, executor, done); });
    EXPECT_TRUE(opened && opened->opened);
    if (opened) space = opened->space;
    intake = intake_on(0, directory);
  }
  ~NamesTenantIntake() override {
    gate.open();  // a failed case may have left a worker in it
    intake->stop();
    if (threaded) threaded->stop();
    pool->stop();
    for (auto& one : witnesses)
      if (one) one->stop();
  }

  std::unique_ptr<TenantIntake> intake_on(size_t i, const dannan::storage::Path& from, dannan::sched::WorkerPool* on = nullptr) {
    return std::make_unique<TenantIntake>(
        stores.api(i), nodes.node(i).context().nodes(), *witnesses[i], files, from, on ? *on : *pool, world.io.get_executor(), clock, wall,
        [this] { return drawn; }, dannan::status::ScopedLogger(log, "aonbharr.tenants"));
  }
  // The pool above runs its work as events of the world, on the thread that steps it, so a gate
  // there would hold the world too. A case that holds a step puts the intake on threads of its own.
  void hold_on_threads() {
    dannan::sched::WorkerPoolConfig config;
    config.threads = 3;
    threaded = std::make_unique<dannan::sched::WorkerPool>(config, gates, &clock, nullptr, [] { return 0.0; });
    threaded->start();
    intake->stop();
    intake = intake_on(0, directory, threaded.get());
  }
  // A lease's holder unheard for a minute loses it, not ten, so a case that waits it out steps a
  // minute of the world's time and not ten: what it proves does not hang on the length.
  static dagda::test::SimStoreOptions store_options() {
    dagda::test::SimStoreOptions out;
    out.configure = [](size_t, dagda::NodeOptions& node) {
      node.leases.absence = lease_absence;
      node.leases.rank_step = seconds(10);
    };
    return out;
  }
  static constexpr milliseconds lease_absence{seconds(60)};
  static sim::NetworkFaults faults() {
    sim::NetworkFaults out;
    out.max_delay_ms = 5;
    return out;
  }
  bool acquainted() {
    for (size_t i = 0; i < nodes.size(); ++i) {
      if (nodes.node(i).context().nodes().active().size() != nodes.size()) return false;
    }
    return true;
  }
  template <class Done>
  bool until(Done&& done, milliseconds bound = seconds(30)) {
    return dagda::test::run_paced(world, std::forward<Done>(done), bound);
  }
  // Steps the world a while, for what must not happen.
  void settle() {
    (void)until([] { return false; }, milliseconds(500));
  }
  template <class T, class Start>
  std::optional<T> call(Start&& start) {
    auto result = std::make_shared<std::optional<T>>();
    start(world.io.get_executor(), [result](T value) { *result = std::move(value); });
    if (!until([&] { return result->has_value(); })) return std::nullopt;
    return *result;
  }

  void leave(const std::string& name, const std::string& contents, const dannan::storage::Path& in = directory) {
    dannan::identity::durable_create_file(in / name, contents, disk);
  }
  bool waits(const std::string& name, const dannan::storage::Path& in = directory) { return disk.stat(in / name).ok(); }
  // Lets a retry come soon after it is waited for. Not at once: the world's time stands still while
  // there is work, and a peer's answer needs it to pass.
  void retries() {
    if (clock.watchers() == 0 || world.now_ms() < next_retry_ms) return;
    next_retry_ms = world.now_ms() + 100;
    clock.advance(seconds(60));
  }
  // The tenant is there, both nodes hold it, and the add's round has ended with the lease given back.
  // The file goes before the lease does, and this node's view shows the release before the members
  // have confirmed it, so a split before the round ends would leave the lease held.
  void add_acme() {
    const auto ended = log->count(LogLevel::debug, round_ended);
    leave("acme", record(serving("acme.org")));
    intake->take_up();
    ASSERT_TRUE(until([&] { return !waits("acme"); }));
    ASSERT_EQ(written("acme"), record(serving("acme.org")));
    ASSERT_TRUE(until([&] { return log->count(LogLevel::debug, round_ended) > ended; })) << told();
    ASSERT_EQ(warnings(), 0u) << told();
  }
  static constexpr const char* round_ended = "a round over the waiting tenants has ended";
  // Two changes to one tenant, left at once on two nodes: each writes the whole record back, so the
  // later would undo the other.
  void change_at_once() {
    const dannan::storage::Path elsewhere = "/var/lib/other/tenants.d";
    const auto other = intake_on(1, elsewhere);
    ASSERT_NO_FATAL_FAILURE(add_acme());
    TenantChange second;
    second.fallback = "/index.html";
    leave("acme.change", record(referrer("no-referrer")));
    leave("acme.change", record(second), elsewhere);
    intake->take_up();
    other->take_up();
    EXPECT_TRUE(until([&] {
      retries();
      return !waits("acme.change") && !waits("acme.change", elsewhere);
    })) << told();
    EXPECT_EQ(written("acme"), record(applied(second, applied(referrer("no-referrer"), serving("acme.org")))));
    EXPECT_TRUE(until([&] { return log->count(LogLevel::info, "is changed") == 2; }));
    other->stop();
  }
  // A change left here and taken up, stopped where it has read the record and not yet written it.
  void hold_between_read_and_write(const TenantChange& change) {
    hold_on_threads();
    files.before_write = [this](const dannan::storage::Path& path) {
      if (path.parent_path() == directory) gate.hold();
    };
    leave("acme.change", record(change));
    intake->take_up();
    ASSERT_TRUE(until([&] { return gate.held(); })) << told();
  }
  // An add left here and taken up, stopped where every member has answered and nothing is written.
  void hold_before_the_add() {
    hold_on_threads();
    files.before_open = [this](const dannan::storage::Path& path, int times) {
      if (path == directory / "acme" && times == 2) gate.hold();  // the second is the look before its write
    };
    leave("acme", record(serving("acme.org")));
    intake->take_up();
    ASSERT_TRUE(until([&] { return gate.held(); })) << told();
  }
  TenantChange waiting_change() {
    auto file = disk.open(directory / "acme.change", dannan::storage::OpenMode::reading());
    std::vector<uint8_t> bytes(tenant_change_max_bytes);
    bytes.resize(file.ok() ? file.value()->read_at(0, bytes).value() : 0);
    return decode_tenant_change(bytes);
  }
  // What went wrong by the log, for a failure's message.
  std::string told() const {
    std::string out = "the log's warnings:";
    for (const auto& line : log->lines(LogLevel::warn)) out += "\n  " + line;
    auto later = log->lines(LogLevel::debug);
    std::erase_if(later, [](const std::string& line) { return line.find(round_ended) != std::string::npos; });
    if (!later.empty()) out += "\nthe last try's reason:\n  " + later.back();
    return out;
  }
  size_t warnings() const { return log->lines(LogLevel::warn).size(); }

  // What the register of `id` holds in the cluster, none for nothing: read from the second node once it
  // is caught up, as a commit is finished before the peers hold it.
  std::optional<std::string> written(const std::string& id) {
    const auto with = call<dagda::CaughtUp>(
        [&](auto executor, auto done) { stores.api(1).heads().caught_up(space, dagda::heads::Freshness::fresh, deadline, executor, done); });
    EXPECT_TRUE(with && with->caught_up);
    return written(id, 1);
  }
  // What it holds in one node's own view, behind its peers or not.
  std::optional<std::string> written(const std::string& id, size_t on) {
    const auto head = call<dagda::HeadReadEvidence>(
        [&](auto executor, auto done) { stores.api(on).heads().read(space, dagda::HeadRead::converged, deadline, executor, done); });
    EXPECT_TRUE(head && head->finished) << (head ? head->why : "no answer");
    if (!head || !head->view) return std::nullopt;
    const auto read = call<dagda::RegisterRead>([&](auto executor, auto done) { stores.api(on).registers().get(space, id, deadline, executor, done); });
    EXPECT_TRUE(read && read->finished) << (read ? read->why : "no answer");
    if (!read || !read->value) return std::nullopt;
    return std::string(read->value->value.begin(), read->value->value.end());
  }
  // Whether a node holds no commit of the space: no head, or genesis (generation 1), which a founder starts
  // with and which holds nothing. Any other read may found the space, or is refused.
  bool unwritten(size_t on) {
    const auto held = stores.api(on).heads().current(space);
    EXPECT_TRUE(held.finished) << held.why;
    return held.finished && (!held.view || held.view->generation <= 1);
  }
  // Each node's own generation of the space, for a failure's message.
  std::string standing() {
    std::string out;
    for (size_t i = 0; i < nodes.size(); ++i) {
      const auto held = stores.api(i).heads().current(space);
      out += "node " + std::to_string(i) + ": " + (held.view ? "generation " + std::to_string(held.view->generation) : "no head " + held.why) + "\n";
    }
    return out + (waits("acme") ? "acme waits\n" : "acme is taken up\n");
  }
  void write(const std::string& id, const std::string& value) {
    const auto done = call<dagda::RegisterEvidence>([&](auto executor, auto ended) {
      stores.api(1).registers().commit(space, {dagda::heads::RegisterOp::put(id, dagda::store::Bytes(value.begin(), value.end()))}, deadline, executor, ended);
    });
    ASSERT_TRUE(done && done->mutation.finished);
  }

  sim::World world{11};
  sim::SimNodes nodes;
  dagda::test::SimStore stores{nodes, store_options()};
  sim::Disk disk{world.random};
  WatchedFiles files{disk};
  Gate gate;
  std::vector<std::unique_ptr<TenantWitness>> witnesses;
  dannan::test::SteppedTime clock;  // the intake's and its workers', moved by hand
  dannan::test::SteppedWall wall;
  uint64_t next_retry_ms = 0;
  double drawn = 0;  // what spreads the retries
  std::shared_ptr<dannan::test::RecordingSink> log = std::make_shared<dannan::test::RecordingSink>();
  dannan::sched::ClassGates gates{&clock, {}, {}, [] { return 0.0; }};
  std::unique_ptr<dannan::sched::WorkerPool> pool;
  std::unique_ptr<dannan::sched::WorkerPool> threaded;  // hold_on_threads()
  dagda::heads::SpaceId space{};
  std::unique_ptr<TenantIntake> intake;
};

TEST_F(NamesTenantIntake, WritesEachRecordLeftAndRemovesItsFile) {
  leave("acme", record(serving("acme.org")));
  leave("zed", record(serving("zed.org")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("acme") && !waits("zed"); }));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
  EXPECT_EQ(written("zed"), record(serving("zed.org")));
  EXPECT_EQ(warnings(), 0u);
  // Its removal is durable, so that a crash does not bring a request back.
  ASSERT_TRUE(until([&] { return log->count(LogLevel::info, "zed") == 1; }));
  disk.crash();
  EXPECT_FALSE(waits("acme"));
  EXPECT_FALSE(waits("zed"));
}

TEST_F(NamesTenantIntake, ALoaderOfTheSameNodeServesTheTenant) {
  TenantLoader loader(stores.api(0), world.io.get_executor(), clock, dannan::status::ScopedLogger(log, "aonbharr.tenants"), TenantLoaderOptions{},
                      [](const LoaderState&, std::shared_ptr<const Tenants>) {});
  leave("acme", record(serving("acme.org")));
  loader.start();
  intake->take_up();
  const bool served = until([&] {
    if (clock.watchers() > 0) clock.advance(seconds(60));  // either may find the other opening the space, and wait
    const auto now = loader.current();
    return now && now->records.contains("acme");
  });
  EXPECT_TRUE(served);
  loader.stop();
}

TEST_F(NamesTenantIntake, ATenantThatHasARecordKeepsIt) {
  write("acme", record(serving("acme.org")));
  leave("acme", record(serving("other.org")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, "acme"), 1u);
  EXPECT_TRUE(waits("acme"));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
  clock.advance(seconds(120));
  settle();
  EXPECT_EQ(warnings(), 1u) << "not a failure, so not tried again";
}

TEST_F(NamesTenantIntake, AFileAlreadyWrittenIsOnlyRemoved) {
  write("acme", record(serving("acme.org")));
  leave("acme", record(serving("acme.org")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("acme"); }));
  EXPECT_EQ(warnings(), 0u);
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
}

TEST_F(NamesTenantIntake, WhatIsNotARecordIsLeftAndNamedOnly) {
  leave("Not An Id", record(serving("bad.org")));
  leave("garbled", "a secret someone put here");
  leave("long", std::string(tenant_max_bytes + 1, 'x'));
  ASSERT_TRUE(disk.make_directories(directory / "nested").ok());
  leave("zed", record(serving("zed.org")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("zed"); })) << "the others do not hold it up";
  EXPECT_EQ(written("zed"), record(serving("zed.org")));
  EXPECT_EQ(warnings(), 4u);
  for (const char* name : {"Not An Id", "garbled", "long", "nested"}) {
    EXPECT_TRUE(waits(name)) << name;
    EXPECT_EQ(log->count(LogLevel::warn, name), 1u) << name;
  }
  EXPECT_EQ(log->count(LogLevel::warn, "a secret"), 0u);
  EXPECT_FALSE(written("garbled"));
  EXPECT_FALSE(written("long"));
}

TEST_F(NamesTenantIntake, LooksOnlyWhenAsked) {
  // No directory is nothing waiting, not a failure.
  intake->take_up();
  settle();
  EXPECT_EQ(warnings(), 0u);
  leave("acme", record(serving("acme.org")));
  clock.advance(seconds(120));
  settle();
  EXPECT_TRUE(waits("acme"));
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("acme"); }));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
}

TEST_F(NamesTenantIntake, TriesAgainAfterTheDiskFails) {
  leave("acme", record(serving("acme.org")));
  disk.cut_after(0);
  intake->take_up();
  ASSERT_TRUE(until([&] { return warnings() == 1; }));
  ASSERT_TRUE(until([&] { return clock.watchers() == 1; }));
  disk.crash();  // the disk is back, with what was durable
  clock.advance(milliseconds(999));
  settle();
  EXPECT_TRUE(waits("acme"));
  clock.advance(milliseconds(1));
  ASSERT_TRUE(until([&] { return !waits("acme"); }));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
  EXPECT_EQ(warnings(), 1u);
}

// Two nodes that failed together do not try again together.
TEST_F(NamesTenantIntake, ARetryComesUpToHalfItsWaitEarly) {
  drawn = 0.5;
  leave("acme", record(serving("acme.org")));
  disk.cut_after(0);
  intake->take_up();
  ASSERT_TRUE(until([&] { return clock.watchers() == 1; }));
  disk.crash();
  clock.advance(milliseconds(749));
  settle();
  EXPECT_TRUE(waits("acme"));
  clock.advance(milliseconds(1));
  EXPECT_TRUE(until([&] { return !waits("acme"); }));
}

// Until 2026-12-11 this said the opposite, that a node cut off adds a tenant and the peers follow. But
// another may have added the id and retired it meanwhile, and this node's write, the later, would
// bring it back: so every member must answer. One line says so, not one a try.
TEST_F(NamesTenantIntake, ATenantIsNotAddedWhileItsNodeIsCutOff) {
  leave("acme", record(serving("acme.org")));
  nodes.network().partition({{0}, {1}});
  intake->take_up();
  EXPECT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, dannan::identity::to_string(nodes.id(1)) + " did not answer"), 1u) << told();
  for (int i = 0; i < 3; ++i) {
    retries();
    settle();
  }
  EXPECT_EQ(warnings(), 1u) << told();
  EXPECT_TRUE(waits("acme"));
  EXPECT_FALSE(written("acme", 0));
  nodes.network().heal();
  ASSERT_TRUE(until([&] { return acquainted(); }));
  EXPECT_TRUE(until([&] {
    retries();
    return !waits("acme");
  })) << told();
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
}

TEST_F(NamesTenantIntake, StopsTrying) {
  leave("acme", record(serving("acme.org")));
  disk.cut_after(0);
  intake->take_up();
  ASSERT_TRUE(until([&] { return clock.watchers() == 1; }));
  intake->stop();
  EXPECT_EQ(clock.watchers(), 0u);
  disk.crash();
  clock.advance(seconds(120));
  intake->take_up();
  settle();
  EXPECT_TRUE(waits("acme"));
}

TEST_F(NamesTenantIntake, AChangeAltersWhatItNamesAndNothingElse) {
  auto before = serving("acme.org");
  before.fallback = "/index.html";
  before.headers = {{"content-security-policy", "default-src 'self'"}};
  write("acme", record(before));
  auto change = referrer("no-referrer");
  change.left = static_cast<int64_t>(wall.unix_ms() / 1000) - 90;
  leave("acme.change", record(change));
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("acme.change") && log->count(LogLevel::info, "acme") == 1; }));
  auto after = before;
  after.headers.push_back({"referrer-policy", "no-referrer"});
  EXPECT_EQ(written("acme"), record(after));
  EXPECT_EQ(warnings(), 0u);
  EXPECT_EQ(log->count(LogLevel::info, "referrer-policy"), 1u);
  EXPECT_EQ(log->count(LogLevel::info, " 90 s"), 1u) << "how long it waited";
  EXPECT_EQ(log->count(LogLevel::info, "no-referrer"), 0u) << "never a value";
  disk.crash();
  EXPECT_FALSE(waits("acme.change"));
}

TEST_F(NamesTenantIntake, AChangeLeftByAClockAheadHasWaitedNothing) {
  write("acme", record(serving("acme.org")));
  auto change = referrer("no-referrer");
  change.left = static_cast<int64_t>(wall.unix_ms() / 1000) + 3600;
  leave("acme.change", record(change));
  intake->take_up();
  ASSERT_TRUE(until([&] { return log->count(LogLevel::info, "acme") == 1; }));
  EXPECT_EQ(log->count(LogLevel::info, " 0 s"), 1u);
}

// A crash between the write and the removal leaves the change to be taken up again.
TEST_F(NamesTenantIntake, AChangeAlreadyMadeIsOnlyRemoved) {
  const auto made = record(applied(referrer("no-referrer"), serving("acme.org")));
  write("acme", made);
  leave("acme.change", record(referrer("no-referrer")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("acme.change"); }));
  EXPECT_EQ(written("acme"), made);
  EXPECT_EQ(warnings(), 0u);
}

TEST_F(NamesTenantIntake, ATenantIsAddedBeforeItIsChanged) {
  leave("acme.change", record(referrer("no-referrer")));
  leave("acme", record(serving("acme.org")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("acme") && !waits("acme.change"); }));
  EXPECT_EQ(written("acme"), record(applied(referrer("no-referrer"), serving("acme.org"))));
  EXPECT_EQ(warnings(), 0u);
}

TEST_F(NamesTenantIntake, AChangeToNoTenantIsLeftAndNamed) {
  leave("acme.change", record(referrer("no-referrer")));
  intake->take_up();  // no node has written a tenant yet
  ASSERT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, "acme.change"), 1u);
  EXPECT_TRUE(waits("acme.change"));
  clock.advance(seconds(120));
  settle();
  EXPECT_EQ(warnings(), 1u) << "not a failure, so not tried again";

  write("zed", record(serving("zed.org")));  // now one has, and it is another
  leave("other.change", record(referrer("no-referrer")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return warnings() == 2; }));
  EXPECT_TRUE(waits("other.change"));
  EXPECT_FALSE(written("acme"));
  EXPECT_FALSE(written("other"));
}

TEST_F(NamesTenantIntake, WhatCannotBeMadeIsLeftAndNamedOnly) {
  write("acme", record(serving("acme.org")));
  write("odd", "not a record");
  leave("zed", record(serving("zed.org")));
  TenantChange except;  // of a tenant that has no fallback to except from
  except.fallback_except = {"/assets/"};
  leave("acme.change", record(except));
  leave("odd.change", record(referrer("no-referrer")));
  leave("garbled.change", "a secret someone put here");
  leave("long.change", std::string(tenant_change_max_bytes + 1, 'x'));
  leave("Not An Id.change", record(referrer("no-referrer")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("zed"); })) << "the others do not hold it up";
  EXPECT_EQ(warnings(), 5u);
  for (const char* name : {"acme.change", "odd.change", "garbled.change", "long.change", "Not An Id.change"}) {
    EXPECT_TRUE(waits(name)) << name;
    EXPECT_EQ(log->count(LogLevel::warn, name), 1u) << name;
  }
  EXPECT_EQ(log->count(LogLevel::warn, "a secret"), 0u);
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
  EXPECT_EQ(written("odd"), "not a record");
}

// The whole record is written back, so a change made to an older one would undo its peers' writes.
TEST_F(NamesTenantIntake, AChangeIsMadeToWhatThePeersHold) {
  leave("acme", record(serving("acme.org")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("acme"); }));
  ASSERT_EQ(written("acme"), record(serving("acme.org")));
  nodes.network().partition({{0}, {1}});
  write("acme", record(serving("moved.org")));
  ASSERT_EQ(written("acme", 0), record(serving("acme.org"))) << "this node is behind";
  nodes.network().heal();
  ASSERT_TRUE(until([&] { return acquainted(); }));
  leave("acme.change", record(referrer("no-referrer")));
  intake->take_up();
  ASSERT_TRUE(until([&] {
    retries();  // the peer may not answer yet
    return !waits("acme.change");
  }));
  EXPECT_EQ(written("acme"), record(applied(referrer("no-referrer"), serving("moved.org"))));
  EXPECT_EQ(log->count(LogLevel::info, "peers compared: 1;"), 1u);
}

// The peer is still in the roster and does not answer.
TEST_F(NamesTenantIntake, AChangeIsNotMadeWhileAPeerDoesNotAnswer) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  nodes.network().partition({{0}, {1}});
  leave("acme.change", record(referrer("no-referrer")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_TRUE(waits("acme.change"));
  EXPECT_EQ(written("acme", 0), record(serving("acme.org")));
}

// The roster has dropped the peer, so there is nobody left to ask: the agreed roster still counts it.
TEST_F(NamesTenantIntake, AChangeOnTheCutOffSideIsNotMadeUntilTheClusterIsWhole) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  nodes.network().partition({{0}, {1}});
  ASSERT_TRUE(until([&] { return nodes.node(0).context().nodes().active().size() == 1; }, seconds(120)));
  leave("acme.change", record(referrer("no-referrer")));
  intake->take_up();
  EXPECT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, dannan::identity::to_string(nodes.id(1)) + " did not answer"), 1u) << "it names the member; " << told();
  for (int i = 0; i < 3; ++i) {
    retries();
    settle();
  }
  EXPECT_TRUE(waits("acme.change"));
  EXPECT_EQ(written("acme", 0), record(serving("acme.org")));

  nodes.network().heal();
  ASSERT_TRUE(until([&] { return acquainted(); }));
  ASSERT_TRUE(until([&] {
    retries();
    return !waits("acme.change");
  }));
  EXPECT_EQ(written("acme"), record(applied(referrer("no-referrer"), serving("acme.org"))));
}

class NamesTenantIntakeOfThree : public NamesTenantIntake {
 protected:
  NamesTenantIntakeOfThree() : NamesTenantIntake(3) {
    const auto opened = call<dagda::SpaceOpened>(
        [&](auto executor, auto done) { stores.api(2).registers().open(tenants_space, test::peer_tenants_options(), deadline, executor, done); });
    EXPECT_TRUE(opened && opened->opened);
  }
};

// Two of three are a majority, and still the third may hold a change that neither of them has: a
// write is finished when its writer alone holds it.
TEST_F(NamesTenantIntakeOfThree, AChangeIsNotMadeWhileOneMemberIsAway) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  nodes.network().partition({{0, 1}, {2}});
  ASSERT_TRUE(until([&] { return nodes.node(0).context().nodes().active().size() == 2; }, seconds(120)));
  leave("acme.change", record(referrer("no-referrer")));
  intake->take_up();
  EXPECT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, dannan::identity::to_string(nodes.id(2)) + " did not answer"), 1u) << told();
  EXPECT_EQ(log->count(LogLevel::warn, "every member of the agreed roster"), 1u) << told();
  EXPECT_TRUE(waits("acme.change"));
  EXPECT_EQ(written("acme", 0), record(serving("acme.org")));

  nodes.network().heal();
  ASSERT_TRUE(until([&] { return acquainted(); }));
  // The member that was away catches up once it is back; the change is made only then.
  const auto back = call<dagda::CaughtUp>(
      [&](auto executor, auto done) { stores.api(2).heads().caught_up(space, dagda::heads::Freshness::fresh, seconds(25), executor, done); });
  const auto evidence = [&] {
    if (!back) return std::string("no answer");
    std::string out = "finished " + std::to_string(back->finished) + ", peers compared " + std::to_string(back->peers_compared) + ", at generation " +
                      std::to_string(back->at.generation) + ", behind [";
    for (const auto& one : back->behind) out += " " + dannan::identity::to_string(one.peer) + "@" + std::to_string(one.head.generation);
    out += " ], unheard [";
    for (const auto& one : back->unheard) out += " " + dannan::identity::to_string(one);
    out += " ], why \"" + back->why + "\"; nodes";
    for (size_t i = 0; i < 3; ++i) out += " " + std::to_string(i) + "=" + dannan::identity::to_string(nodes.id(i));
    return out;
  };
  ASSERT_TRUE(back && back->caught_up) << evidence();
  ASSERT_TRUE(until([&] {
    retries();
    return !waits("acme.change");
  })) << told();
  EXPECT_EQ(written("acme"), record(applied(referrer("no-referrer"), serving("acme.org"))));
  EXPECT_EQ(log->count(LogLevel::info, "peers compared: 2;"), 1u);
}

// Two intakes asked together. This does not force the order of their work, so it does not prove that
// neither change can be lost; the tests that hold one between its read and its write do.
TEST_F(NamesTenantIntake, ChangesAtOnceOnTwoNodesAreBothMade) { change_at_once(); }

// The operator may remove a change and leave another while the first is made.
TEST_F(NamesTenantIntake, AChangeLeftWhileAnotherIsMadeIsMadeToo) {
  write("acme", record(serving("acme.org")));
  leave("acme.change", record(referrer("no-referrer")));
  TenantChange second;
  second.fallback = "/index.html";
  files.before_open = [&](const dannan::storage::Path& path, int times) {
    if (path.filename() != "acme.change" || times != 3) return;  // the third is the look before its removal
    ASSERT_TRUE(disk.remove(path).ok());
    leave("acme.change", record(second));
  };
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("acme.change"); }));
  EXPECT_EQ(written("acme"), record(applied(second, applied(referrer("no-referrer"), serving("acme.org")))));
  EXPECT_EQ(warnings(), 0u);
}

// As above, before the first has written anything: it was taken back, so it is not made.
TEST_F(NamesTenantIntake, AChangeTakenBackBeforeItIsMadeIsNotMade) {
  write("acme", record(serving("acme.org")));
  leave("acme.change", record(referrer("no-referrer")));
  TenantChange second;
  second.fallback = "/index.html";
  files.before_open = [&](const dannan::storage::Path& path, int times) {
    if (path.filename() != "acme.change" || times != 2) return;  // the second is the look before its base is put in
    ASSERT_TRUE(disk.remove(path).ok());
    leave("acme.change", record(second));
  };
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("acme.change"); }));
  EXPECT_EQ(written("acme"), record(applied(second, serving("acme.org"))));
  EXPECT_EQ(warnings(), 0u);
}

// The change was begun on a record that is not there now, and what is there does not hold it: it may
// have been made and written over since, so it is the operator's to judge.
TEST_F(NamesTenantIntake, AChangeBegunOnAnotherRecordIsLeftAndItsDifferencesNamed) {
  write("acme", record(serving("acme.org")));
  auto change = referrer("no-referrer");
  change.base.emplace().bytes.front() = 1;
  leave("acme.change", record(change));
  intake->take_up();
  ASSERT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, "referrer-policy"), 1u) << told();
  EXPECT_EQ(log->count(LogLevel::warn, "no-referrer"), 0u) << "never a value";
  EXPECT_TRUE(waits("acme.change"));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
  clock.advance(seconds(120));
  settle();
  EXPECT_EQ(warnings(), 1u) << "not a failure, so not tried again";
}

// Both would read the same record: the second may not read it until the first has written, and then
// it starts from what the first wrote.
TEST_F(NamesTenantIntake, AChangeWaitsForOneThatHasReadAndNotWritten) {
  const dannan::storage::Path elsewhere = "/var/lib/other/tenants.d";
  const auto other = intake_on(1, elsewhere);
  ASSERT_NO_FATAL_FAILURE(add_acme());
  ASSERT_NO_FATAL_FAILURE(hold_between_read_and_write(referrer("no-referrer")));
  TenantChange second;
  second.fallback = "/index.html";
  leave("acme.change", record(second), elsewhere);
  other->take_up();
  EXPECT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, "the lease for changing tenants"), 1u) << told();
  EXPECT_TRUE(waits("acme.change", elsewhere));
  EXPECT_EQ(written("acme"), record(serving("acme.org"))) << "neither has written";

  gate.open();
  EXPECT_TRUE(until([&] {
    retries();
    return !waits("acme.change") && !waits("acme.change", elsewhere);
  })) << told();
  EXPECT_EQ(written("acme"), record(applied(second, applied(referrer("no-referrer"), serving("acme.org")))));
  other->stop();
}

// The lease ran out while its holder stood between its read and its write, cut off for longer than a
// lease waits: another change is made whole meanwhile, and the holder's write must not undo it.
TEST_F(NamesTenantIntakeOfThree, AChangeHeldPastItsLeaseDoesNotUndoAnothers) {
  const dannan::storage::Path elsewhere = "/var/lib/other/tenants.d";
  const auto other = intake_on(1, elsewhere);
  ASSERT_NO_FATAL_FAILURE(add_acme());
  ASSERT_NO_FATAL_FAILURE(hold_between_read_and_write(referrer("no-referrer")));
  nodes.network().partition({{0}, {1, 2}});
  std::optional<dagda::lease::Acquisition> got;
  const auto had = [&] { return got && got->outcome == dagda::lease::Acquisition::Outcome::taken; };
  for (int steps = 0; steps < 3 * lease_absence / seconds(15) && !had(); ++steps) {
    (void)until([] { return false; }, seconds(15));
    got = call<dagda::lease::Acquisition>([&](auto executor, auto done) { stores.api(1).leases().acquire(tenants_space, "change", deadline, executor, done); });
  }
  ASSERT_TRUE(had()) << (got ? got->why : "no answer");
  nodes.network().heal();
  ASSERT_TRUE(until([&] { return acquainted(); }, seconds(120)));

  TenantChange second;
  second.fallback = "/index.html";
  leave("acme.change", record(second), elsewhere);
  other->take_up();
  ASSERT_TRUE(until([&] {
    retries();
    return !waits("acme.change", elsewhere);
  })) << told();
  ASSERT_EQ(written("acme", 0), record(applied(second, serving("acme.org")))) << "the holder's node has it";

  gate.open();
  EXPECT_TRUE(until([&] {
    retries();
    return log->count(LogLevel::warn, "referrer-policy") == 1;
  })) << told();
  EXPECT_TRUE(waits("acme.change"));
  EXPECT_EQ(written("acme"), record(applied(second, serving("acme.org"))));
  other->stop();
}

// A write is finished when its writer alone holds it, so a member that goes away between the read and
// the write leaves the outcome open until it is back.
TEST_F(NamesTenantIntakeOfThree, AChangeIsNotSaidToBeMadeUntilEveryMemberHoldsIt) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  ASSERT_NO_FATAL_FAILURE(hold_between_read_and_write(referrer("no-referrer")));
  EXPECT_EQ(written("acme"), record(serving("acme.org"))) << "the base is in the file before the record is written";
  nodes.network().partition({{0, 1}, {2}});
  gate.open();
  EXPECT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, "is not known"), 1u) << told();
  EXPECT_EQ(log->count(LogLevel::warn, dannan::identity::to_string(nodes.id(2)) + " did not answer"), 1u) << told();
  EXPECT_EQ(log->count(LogLevel::info, "is changed"), 0u);
  EXPECT_EQ(written("acme", 0), record(applied(referrer("no-referrer"), serving("acme.org"))));
  disk.crash();
  ASSERT_TRUE(waits("acme.change"));
  EXPECT_TRUE(waiting_change().base) << "on the disk, not only written";

  nodes.network().heal();
  ASSERT_TRUE(until([&] { return acquainted(); }, seconds(120)));
  EXPECT_TRUE(until([&] {
    retries();
    return !waits("acme.change");
  })) << told();
  EXPECT_TRUE(until([&] { return log->count(LogLevel::info, "is changed") == 1; }));
  EXPECT_EQ(log->count(LogLevel::info, "peers compared: 2;"), 1u);
}

// The agreed roster is each node's own: one that has dropped a member would not ask it.
TEST_F(NamesTenantIntakeOfThree, AChangeIsNotMadeWhileTheRostersDiffer) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  ASSERT_TRUE(nodes.node(1).context().nodes().retire(nodes.id(2)));
  leave("acme.change", record(referrer("no-referrer")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, "the agreed roster here is not that of " + dannan::identity::to_string(nodes.id(1))), 1u) << told();
  EXPECT_TRUE(waits("acme.change"));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
}

// The member was down while the id was added elsewhere and retired, and starts cut off.
TEST_F(NamesTenantIntake, AnIdRetiredWhileItsMemberWasDownIsNotAddedAgain) {
  intake->stop();
  intake.reset();
  witnesses[0]->stop();
  witnesses[0].reset();
  nodes.stop(0);
  write("acme", record(serving("acme.org")));
  auto retired = serving("acme.org");
  retired.hosts.clear();
  write("acme", record(retired));
  nodes.network().partition({{0}, {1}});
  nodes.start(0);
  auto& context = nodes.node(0).context();
  witnesses[0] = std::make_unique<TenantWitness>(stores.api(0), context.nodes(), context.routes(), world.io.get_executor(), deadline);
  intake = intake_on(0, directory);

  leave("acme", record(serving("old.org")));
  intake->take_up();
  EXPECT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, dannan::identity::to_string(nodes.id(1)) + " did not answer"), 1u) << told();
  retries();
  settle();
  EXPECT_TRUE(waits("acme"));

  nodes.network().heal();
  ASSERT_TRUE(until([&] { return acquainted(); }, seconds(120)));
  EXPECT_TRUE(until([&] {
    retries();
    return log->count(LogLevel::warn, "has a record already") == 1;
  })) << told();
  EXPECT_TRUE(waits("acme"));
  EXPECT_EQ(written("acme"), record(retired));
  EXPECT_EQ(written("acme", 0), record(retired));
}

TEST_F(NamesTenantIntake, OfTwoAddsOfOneIdAtOnceOneIsMade) {
  const dannan::storage::Path elsewhere = "/var/lib/other/tenants.d";
  const auto other = intake_on(1, elsewhere);
  ASSERT_NO_FATAL_FAILURE(hold_before_the_add());
  leave("acme", record(serving("other.org")), elsewhere);
  other->take_up();
  EXPECT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, "the lease for changing tenants"), 1u) << told();
  EXPECT_FALSE(written("acme")) << "neither has written";
  gate.open();
  EXPECT_TRUE(until([&] {
    retries();
    return !waits("acme") && log->count(LogLevel::warn, "has a record already") == 1;
  })) << told();
  EXPECT_TRUE(waits("acme", elsewhere));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
  EXPECT_EQ(log->count(LogLevel::info, "is added"), 1u);
  other->stop();
}

// The id is given to another between the members' answers and the write, as by a node that took the
// lease when it ran out: the write is on condition that there is no record still.
TEST_F(NamesTenantIntake, AnAddHeldPastItsLeaseDoesNotUndoAnothers) {
  ASSERT_NO_FATAL_FAILURE(hold_before_the_add());
  write("acme", record(serving("other.org")));
  ASSERT_TRUE(until([&] { return written("acme", 0) == record(serving("other.org")); })) << "the holder's node has it";
  gate.open();
  EXPECT_TRUE(until([&] {
    retries();
    return log->count(LogLevel::warn, "has a record already") == 1;
  })) << told();
  EXPECT_TRUE(waits("acme"));
  EXPECT_EQ(log->count(LogLevel::info, "is added"), 0u);
  EXPECT_EQ(written("acme"), record(serving("other.org")));
}

TEST_F(NamesTenantIntakeOfThree, ATenantIsNotAddedWhileOneMemberIsSilent) {
  nodes.network().partition({{0, 1}, {2}});  // the roster has it still
  leave("acme", record(serving("acme.org")));
  intake->take_up();
  EXPECT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, dannan::identity::to_string(nodes.id(2)) + " did not answer"), 1u) << told();
  EXPECT_TRUE(waits("acme"));
  EXPECT_FALSE(written("acme", 0));
}

// The lease does not stand in for the members' answers: they count after the write as before it.
TEST_F(NamesTenantIntakeOfThree, AnAddIsNotSaidToBeMadeAfterASplitBeforeItsWrite) {
  ASSERT_NO_FATAL_FAILURE(hold_before_the_add());
  nodes.network().partition({{0}, {1, 2}});
  gate.open();
  EXPECT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, "whether the tenant acme is added is not known"), 1u) << told();
  EXPECT_EQ(log->count(LogLevel::warn, dannan::identity::to_string(nodes.id(1)) + " did not answer"), 1u) << told();
  EXPECT_EQ(log->count(LogLevel::info, "is added"), 0u);
  EXPECT_TRUE(waits("acme"));
  EXPECT_EQ(written("acme", 0), record(serving("acme.org")));
  nodes.network().heal();
  ASSERT_TRUE(until([&] { return acquainted(); }, seconds(120)));
  EXPECT_TRUE(until([&] {
    retries();
    return !waits("acme");
  })) << told();
  EXPECT_TRUE(until([&] { return log->count(LogLevel::info, "is added") == 1; }));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
}

// Both nodes write the tenant while they are cut off from each other.
class NamesTenantIntakeApart : public NamesTenantIntake {
 protected:
  // What a node holds at acme's key, every record of it.
  std::optional<dagda::heads::Register> held(size_t on) {
    auto read = call<dagda::RegisterRead>([&](auto executor, auto done) { stores.api(on).registers().get(space, "acme", deadline, executor, done); });
    EXPECT_TRUE(read && read->finished) << (read ? read->why : "no answer");
    if (!read || !read->value) return std::nullopt;
    read->value->siblings = std::move(read->siblings);
    return std::move(read->value);
  }
  size_t records(size_t on) {
    const auto there = held(on);
    return there ? 1 + there->siblings.size() : 0;
  }
  std::optional<dagda::RegisterEvidence> put(size_t on, const Tenant& tenant, dagda::heads::RegisterExpect expect) {
    const auto bytes = encode(tenant);
    return call<dagda::RegisterEvidence>([&](auto executor, auto done) {
      stores.api(on).registers().commit(space, {dagda::heads::RegisterOp::put("acme", dagda::store::Bytes(bytes.begin(), bytes.end()), {}, {}, expect)},
                                        deadline, executor, done);
    });
  }
  // The tenant is added, then written as `first` on the first node and as `second` on the other.
  void write_apart(const Tenant& first, const Tenant& second) {
    ASSERT_NO_FATAL_FAILURE(add_acme());
    const auto before = held(0);
    ASSERT_TRUE(before);
    const auto over = dagda::heads::RegisterExpect::settling(dagda::heads::RegisterMap::tokens(*before));
    nodes.network().partition({{0}, {1}});
    const auto here = put(0, first, over);
    ASSERT_TRUE(here && here->mutation.outcome) << "it stands on its node, short of a majority";
    const auto there = put(1, second, over);
    ASSERT_TRUE(there && there->mutation.outcome);
    nodes.network().heal();
    ASSERT_TRUE(until([&] { return acquainted(); }, seconds(120)));
    ASSERT_TRUE(until([&] { return records(0) == 2 && records(1) == 2; }, seconds(120))) << "neither record is lost";
  }
  Tenant served() {
    const auto there = held(0);
    EXPECT_TRUE(there);
    return there ? tenant_entry(*there).tenant : Tenant{};
  }
  static Tenant retired() {
    auto tenant = serving("acme.org");
    tenant.hosts.clear();
    return tenant;
  }
  // One side retired the tenant and the other changed it: no change makes it live, and one that asks
  // for its retirement settles it.
  void stays_retired(const Tenant& first, const Tenant& second) {
    ASSERT_NO_FATAL_FAILURE(write_apart(first, second));
    EXPECT_TRUE(served().hosts.empty());
    TenantChange back;
    back.hosts = {"acme.org"};
    leave("acme.change", record(back));
    intake->take_up();
    ASSERT_TRUE(until([&] { return warnings() == 1; }));
    EXPECT_TRUE(waits("acme.change"));
    EXPECT_EQ(records(1), 2u) << "nothing was written; " << told();

    ASSERT_TRUE(disk.remove(directory / "acme.change").ok());
    TenantChange retire;
    retire.hosts.emplace();
    leave("acme.change", record(retire));
    intake->take_up();
    ASSERT_TRUE(until([&] {
      retries();
      return !waits("acme.change");
    })) << told();
    ASSERT_TRUE(until([&] { return records(0) == 1 && records(1) == 1; }));
    EXPECT_TRUE(served().hosts.empty());
  }
};

TEST_F(NamesTenantIntakeApart, AChangeSettlesTwoRecordsIntoOne) {
  const auto first = applied(referrer("no-referrer"), serving("acme.org"));
  ASSERT_NO_FATAL_FAILURE(write_apart(first, serving("acme.net")));
  const auto before = served();
  TenantChange change;
  change.fallback = "/index.html";
  leave("acme.change", record(change));
  intake->take_up();
  ASSERT_TRUE(until([&] {
    retries();
    return !waits("acme.change");
  })) << told();
  EXPECT_EQ(written("acme"), record(applied(change, before)));
  EXPECT_EQ(records(0), 1u);
  EXPECT_EQ(records(1), 1u);
}

// The change asks for nothing that is not served, and the tenant is not settled until it is written.
TEST_F(NamesTenantIntakeApart, AChangeThatAsksForWhatIsServedSettlesToo) {
  ASSERT_NO_FATAL_FAILURE(write_apart(serving("acme.org"), serving("acme.net")));
  const auto before = served();
  TenantChange change;
  change.hosts = before.hosts;
  leave("acme.change", record(change));
  intake->take_up();
  ASSERT_TRUE(until([&] {
    retries();
    return !waits("acme.change");
  })) << told();
  EXPECT_EQ(written("acme"), record(before));
  EXPECT_EQ(records(0), 1u);
  EXPECT_EQ(records(1), 1u);
}

TEST_F(NamesTenantIntakeApart, ATenantRetiredHereAndChangedThereStaysRetired) { stays_retired(retired(), serving("acme.net")); }
TEST_F(NamesTenantIntakeApart, ATenantChangedHereAndRetiredThereStaysRetired) { stays_retired(serving("acme.net"), retired()); }

// Of one record too: a tenant that was retired is not brought back by giving it a host.
TEST_F(NamesTenantIntakeApart, ARetiredTenantIsNotGivenAHost) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  write("acme", record(retired()));
  TenantChange back;
  back.hosts = {"acme.org"};
  leave("acme.change", record(back));
  intake->take_up();
  ASSERT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_TRUE(waits("acme.change"));
  EXPECT_EQ(written("acme"), record(retired()));
}

// Settled by another since: what the change was begun on is not there, though a record of it is.
TEST_F(NamesTenantIntakeApart, AChangeBegunOnTwoRecordsIsNotMadeToTheOneTheyBecame) {
  ASSERT_NO_FATAL_FAILURE(write_apart(serving("acme.org"), serving("acme.net")));
  const auto two = held(1);
  ASSERT_TRUE(two);
  auto change = referrer("no-referrer");
  change.base = digest_of(*two);
  const auto settled = put(1, serving("acme.net"), dagda::heads::RegisterExpect::settling(dagda::heads::RegisterMap::tokens(*two)));
  ASSERT_TRUE(settled && settled->mutation.finished);
  leave("acme.change", record(change));
  intake->take_up();
  ASSERT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, "was written by another since this change was begun"), 1u) << told();
  EXPECT_TRUE(waits("acme.change"));
  EXPECT_EQ(written("acme"), record(serving("acme.net")));
}

// The store's half of it: a settle is made of all the records its writer read, or not at all.
TEST_F(NamesTenantIntakeApart, ASettleThatNamesOneOfTwoIsRefused) {
  ASSERT_NO_FATAL_FAILURE(write_apart(serving("acme.org"), serving("acme.net")));
  const auto two = held(1);
  ASSERT_TRUE(two);
  auto tokens = dagda::heads::RegisterMap::tokens(*two);
  ASSERT_EQ(tokens.size(), 2u);
  tokens.resize(1);
  const auto refused = put(1, serving("acme.net"), dagda::heads::RegisterExpect::settling(tokens));
  ASSERT_TRUE(refused);
  EXPECT_TRUE(refused->conflict);
  EXPECT_EQ(records(1), 2u);
}

// A member of an older version cannot read two records at one key, so the first tenant waits for it: its
// file is kept, the member is named, and the add is made once the member says it can. Neither node says so
// here: the second can read the form whatever it says, and would found the space when it is asked.
TEST_F(NamesTenantIntake, TheFirstTenantWaitsForAMemberThatCannotReadTheForm) {
  const auto heard_to_read = [&](size_t on, size_t of) {
    for (const auto& member : nodes.node(on).context().nodes().roster())
      if (member.id == nodes.id(of)) return (member.advert_u64(dagda::heads::forms_advert).value_or(0) & dagda::heads::forms_keep_both) != 0;
    return false;
  };
  ASSERT_TRUE(until([&] { return heard_to_read(0, 1) && heard_to_read(1, 0); }));
  for (size_t i = 0; i < 2; ++i) nodes.node(i).context().nodes().withdraw(dagda::heads::forms_advert);
  ASSERT_TRUE(until([&] { return !heard_to_read(0, 1) && !heard_to_read(1, 0); }));

  leave("acme", record(serving("acme.org")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return warnings() == 1; })) << standing() << told();
  EXPECT_EQ(log->count(LogLevel::warn, dannan::identity::to_string(nodes.id(1))), 1u) << "it names the member; " << told();
  EXPECT_TRUE(waits("acme"));
  EXPECT_TRUE(unwritten(0) && unwritten(1)) << standing();

  for (size_t i = 0; i < 2; ++i)
    nodes.node(i).context().nodes().advertise(dagda::heads::forms_advert, dannan::membership::u64_advert(dagda::heads::forms_keep_both));
  ASSERT_TRUE(until([&] { return heard_to_read(0, 1) && heard_to_read(1, 0); }));
  EXPECT_TRUE(until([&] {
    retries();
    return !waits("acme");
  })) << told();
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
}

// The admin API's writes, asked of the intake on the first node.
class NamesTenantIntakeRequest : public NamesTenantIntake {
 protected:
  using Outcome = TenantWritten::Outcome;

  static TenantWrite adding(const std::string& id, const Tenant& tenant) { return {TenantWrite::Kind::add, id, tenant, {}}; }
  // A change to `wanted`, asked of the record `read`: of what the cluster holds now when that is it, and
  // of an entry nobody holds when it is not.
  TenantWrite changing(const std::string& id, const Tenant& wanted, const Tenant& read) {
    dannan::identity::Hash256 asked{};
    if (unwritten(1)) return {TenantWrite::Kind::change, id, wanted, [](const dannan::identity::Hash256&) { return false; }};
    const auto held = call<dagda::RegisterRead>([&](auto executor, auto done) { stores.api(1).registers().get(space, id, deadline, executor, done); });
    EXPECT_TRUE(held && held->finished) << (held ? held->why : "no answer");
    if (held && held->value && std::string(held->value->value.begin(), held->value->value.end()) == record(read)) asked = digest_of(*held->value);
    return {TenantWrite::Kind::change, id, wanted, [asked](const dannan::identity::Hash256& digest) { return digest == asked; }};
  }
  std::optional<TenantWritten> ask(TenantWrite asked) {
    return call<TenantWritten>([&](auto executor, auto done) { intake->request(std::move(asked), executor, done); });
  }
  // Asked, and not waited for.
  std::shared_ptr<std::optional<TenantWritten>> asking(TenantWrite asked) {
    auto answer = std::make_shared<std::optional<TenantWritten>>();
    intake->request(std::move(asked), world.io.get_executor(), [answer](TenantWritten written) { *answer = std::move(written); });
    return answer;
  }
  // An add asked for, stopped where every member has answered and its file is left, and nothing is
  // written: the second look at the file is the one before its write.
  std::shared_ptr<std::optional<TenantWritten>> held_add() {
    hold_on_threads();
    files.before_open = [this](const dannan::storage::Path& path, int times) {
      if (path == directory / "acme" && times == 2) gate.hold();
    };
    auto answer = asking(adding("acme", serving("acme.org")));
    EXPECT_TRUE(until([&] { return gate.held(); })) << told();
    return answer;
  }
  static Tenant settled() {
    Tenant tenant = serving("acme.net");
    tenant.fallback = "/index.html";
    tenant.headers = {{"x-frame-options", "DENY"}};
    return tenant;
  }
};

std::string text(const dannan::net::Bytes& bytes) { return {bytes.begin(), bytes.end()}; }

TEST_F(NamesTenantIntakeRequest, AnAddIsAnsweredWhenEveryMemberHoldsIt) {
  const auto answer = ask(adding("acme", serving("acme.org")));
  ASSERT_TRUE(answer) << told();
  EXPECT_EQ(answer->outcome, Outcome::made) << answer->why;
  EXPECT_EQ(text(answer->record), record(serving("acme.org")));
  EXPECT_FALSE(waits("acme"));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
  EXPECT_EQ(warnings(), 0u) << told();
}

TEST_F(NamesTenantIntakeRequest, AnAddOfAnIdThatHasARecordWritesNothing) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  const auto answer = ask(adding("acme", serving("acme.net")));
  ASSERT_TRUE(answer) << told();
  EXPECT_EQ(answer->outcome, Outcome::duplicate) << answer->why;
  EXPECT_FALSE(waits("acme"));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
}

TEST_F(NamesTenantIntakeRequest, WhatNoRecordCanCarryIsRefusedAndWritesNothing) {
  Tenant unordered = serving("b.org");
  unordered.hosts = {"b.org", "a.org"};
  const auto answer = ask(adding("acme", unordered));
  ASSERT_TRUE(answer) << told();
  EXPECT_EQ(answer->outcome, Outcome::refused) << answer->why;
  EXPECT_FALSE(waits("acme"));
  EXPECT_FALSE(written("acme"));
}

TEST_F(NamesTenantIntakeRequest, AChangeIsMadeToTheRecordReadAndKeepsTheKeys) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  Tenant wanted = settled();
  wanted.upload_keys = {UploadKey{"other", {}, "/x/"}};  // not the API's to change
  const auto answer = ask(changing("acme", wanted, serving("acme.org")));
  ASSERT_TRUE(answer) << told();
  EXPECT_EQ(answer->outcome, Outcome::made) << answer->why;
  EXPECT_EQ(text(answer->record), record(settled()));
  EXPECT_FALSE(waits("acme.change"));
  EXPECT_EQ(written("acme"), record(settled()));
  EXPECT_EQ(log->count(LogLevel::info, "is changed"), 1u);
}

TEST_F(NamesTenantIntakeRequest, AChangeOfARecordNotReadWritesNothing) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  const auto answer = ask(changing("acme", settled(), serving("acme.net")));
  ASSERT_TRUE(answer) << told();
  EXPECT_EQ(answer->outcome, Outcome::changed) << answer->why;
  EXPECT_FALSE(waits("acme.change"));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
}

TEST_F(NamesTenantIntakeRequest, AChangeOfNoTenantWritesNothing) {
  const auto answer = ask(changing("acme", settled(), serving("acme.org")));
  ASSERT_TRUE(answer) << told();
  EXPECT_EQ(answer->outcome, Outcome::absent) << answer->why;
  EXPECT_FALSE(waits("acme.change"));
}

TEST_F(NamesTenantIntakeRequest, AChangeOfNothingIsMadeAtOnce) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  const auto answer = ask(changing("acme", serving("acme.org"), serving("acme.org")));
  ASSERT_TRUE(answer) << told();
  EXPECT_EQ(answer->outcome, Outcome::made) << answer->why;
  EXPECT_EQ(text(answer->record), record(serving("acme.org")));
  EXPECT_EQ(log->count(LogLevel::info, "is changed"), 0u) << "nothing was written";
}

// An operator's file for the tenant waits: the request is not queued behind it, of either kind.
TEST_F(NamesTenantIntakeRequest, AWriteIsBusyWhileAnOperatorsFileWaits) {
  leave("zed", record(serving("zed.org")));
  const auto add = ask(adding("zed", serving("zed.net")));
  ASSERT_TRUE(add) << told();
  EXPECT_EQ(add->outcome, Outcome::busy) << add->why;
  EXPECT_EQ(written("zed"), std::nullopt);

  ASSERT_NO_FATAL_FAILURE(add_acme());
  leave("acme.change", record(referrer("no-referrer")));
  const auto change = ask(changing("acme", settled(), serving("acme.org")));
  ASSERT_TRUE(change) << told();
  EXPECT_EQ(change->outcome, Outcome::busy) << change->why;
  EXPECT_EQ(waiting_change(), referrer("no-referrer")) << "the operator's file is as it was";
}

TEST_F(NamesTenantIntakeRequest, AWriteIsUnavailableWhileAMemberIsAway) {
  nodes.network().partition({{0}, {1}});
  const auto answer = ask(adding("acme", serving("acme.org")));
  ASSERT_TRUE(answer) << told();
  EXPECT_EQ(answer->outcome, Outcome::unavailable) << answer->why;
  EXPECT_FALSE(waits("acme"));
  nodes.network().heal();
  ASSERT_TRUE(until([&] { return acquainted(); }, seconds(120)));
  EXPECT_EQ(written("acme"), std::nullopt);
}

// One write waits for a tenant at a time; one not made by its deadline is unknown, and is made later.
TEST_F(NamesTenantIntakeRequest, AWriteNotMadeByItsDeadlineIsUnknownAndItsFileStays) {
  const auto first = held_add();
  const auto second = ask(adding("acme", serving("acme.net")));
  ASSERT_TRUE(second) << told();
  EXPECT_EQ(second->outcome, Outcome::busy) << second->why;
  EXPECT_FALSE(first->has_value());

  clock.advance(TenantIntakeOptions{}.request_deadline + milliseconds(1));
  ASSERT_TRUE(until([&] { return first->has_value(); })) << told();
  EXPECT_EQ((*first)->outcome, Outcome::unknown) << (*first)->why;
  EXPECT_TRUE(waits("acme"));

  gate.open();
  EXPECT_TRUE(until([&] {
    retries();
    return !waits("acme");
  })) << told();
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
}

TEST_F(NamesTenantIntakeRequest, StopAnswersAWaitingWriteUnknown) {
  const auto answer = held_add();
  intake->stop();
  ASSERT_TRUE(until([&] { return answer->has_value(); })) << told();
  EXPECT_EQ((*answer)->outcome, Outcome::unknown) << (*answer)->why;
  EXPECT_TRUE(waits("acme"));
  const auto after = ask(adding("zed", serving("zed.org")));
  ASSERT_TRUE(after);
  EXPECT_EQ(after->outcome, Outcome::unavailable) << "nothing is asked once stopped";
}

// Forced order: the request's file is left, and before its round looks at it another writes the id.
// The round refuses it (judge_new), answers the caller, and removes the file, as nobody else would.
TEST_F(NamesTenantIntakeRequest, AnAddOvertakenBeforeItsRoundIsAnsweredAndItsFileRemoved) {
  hold_on_threads();
  files.before_open = [this](const dannan::storage::Path& path, int times) {
    if (path == directory / "acme" && times == 1) gate.hold();
  };
  const auto answer = asking(adding("acme", serving("acme.org")));
  ASSERT_TRUE(until([&] { return gate.held(); })) << told();
  EXPECT_TRUE(waits("acme")) << "the round looks at a file left";
  ASSERT_NO_FATAL_FAILURE(write("acme", record(serving("acme.net"))));
  gate.open();
  ASSERT_TRUE(until([&] { return answer->has_value(); })) << told();
  EXPECT_EQ((*answer)->outcome, Outcome::duplicate) << (*answer)->why;
  EXPECT_TRUE(until([&] { return !waits("acme"); })) << "its file is removed";
  EXPECT_EQ(written("acme"), record(serving("acme.net")));
  EXPECT_EQ(log->count(LogLevel::info, "is not made (duplicate), and its file is removed"), 1u) << told();
  EXPECT_EQ(warnings(), 0u) << told();
}

}  // namespace
}  // namespace aonbharr::names
