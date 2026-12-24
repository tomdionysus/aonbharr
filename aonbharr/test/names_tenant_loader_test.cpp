//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// TODO/2026-12-07-namespace-and-entries.md, "The tenant loader": a load at one head, published
// whole; following the space by watch and changed(), a burst costing one catch-up; a record that
// will not decode, or a key that is not a tenant id, refused and not served; a host two tenants
// claim served by neither; the tenants_bytes bound, of the records' bytes and never a count of them
// (law 4, discipline 5; the capability principle); a failure retried by the
// one work-item policy on the injected time, never a sleep (discipline 2); stop() telling nothing
// more. On Dagda's SimStore, every store call asynchronous, the world stepped with run_paced.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_loader.h"
#include "aonbharr/test/fixtures/tenants_space.h"
#include "dagda/context.h"
#include "dagda/test/fixtures/sim_nodes.h"
#include "dannan/status/log.h"
#include "dannan/test/fixtures/stepped_time.h"

namespace aonbharr::names {
namespace {

using dagda::Context;
using dannan::test::sim::NetworkFaults;
using dannan::test::sim::SimNodes;
using dannan::test::sim::World;

constexpr std::chrono::milliseconds deadline{10000};

template <class T, class Start>
std::optional<T> call(World& world, Start&& start) {
  auto result = std::make_shared<std::optional<T>>();
  start(world.io.get_executor(), [result](T value) { *result = std::move(value); });
  if (!dagda::test::run_paced(world, [&] { return result->has_value(); })) return std::nullopt;
  return *result;
}

bool everyone_knows_everyone(SimNodes& nodes) {
  for (size_t i = 0; i < nodes.size(); ++i) {
    if (!nodes.up(i)) return false;
    const auto roster = nodes.node(i).context().nodes().active();
    for (size_t j = 0; j < nodes.size(); ++j)
      if (i != j && std::none_of(roster.begin(), roster.end(), [&](const auto& record) { return record.id == nodes.id(j); })) return false;
  }
  return true;
}

Tenant serving(std::vector<std::string> hosts) {
  Tenant tenant;
  tenant.hosts = std::move(hosts);
  tenant.entries_max = 1000;
  tenant.upload_max = 1 << 20;
  return tenant;
}

dagda::store::Bytes record(const Tenant& tenant) {
  const auto bytes = encode(tenant);
  return dagda::store::Bytes(bytes.begin(), bytes.end());
}

dagda::store::Bytes bytes(std::string_view text) { return dagda::store::Bytes(text.begin(), text.end()); }

// What the observer was told, in order.
struct Told {
  std::vector<LoaderState> states;
  std::vector<std::shared_ptr<const Tenants>> snapshots;
};

// A cluster of `size` simulated stores and a loader on node 0, made but not started. A node opens a
// register space once (Dagda's Registers::open), and on node 0 that is the loader's: the records
// are written on its peers, which have the space open, as a member's are by the rest of the
// cluster.
class Fixture {
 public:
  explicit Fixture(size_t size = 2, TenantLoaderOptions options = {}, bool open = true) : world(11), nodes(world, size, faults(), 0, 0, false), stores(nodes) {
    nodes.start_all();
    EXPECT_TRUE(dagda::test::run_paced(world, [&] { return everyone_knows_everyone(nodes); }));
    if (open)
      for (size_t i = 1; i < size; ++i) space = opened(i, test::peer_tenants_options());
    make_loader(options);
  }
  ~Fixture() { loader->stop(); }

  // Node 0 stopped and started again with its state kept, and a new loader on it, not started.
  void restart_first() {
    loader->stop();
    loader.reset();
    nodes.restart(0);
    make_loader({});
  }

  static NetworkFaults faults() {
    NetworkFaults out;
    out.max_delay_ms = 5;
    return out;
  }

  dagda::heads::SpaceId opened(size_t node, dagda::heads::RegisterOptions options) {
    const auto result =
        call<dagda::SpaceOpened>(world, [&](auto executor, auto done) { stores.api(node).registers().open(tenants_space, options, deadline, executor, done); });
    EXPECT_TRUE(result && result->opened) << (result ? result->why : "never answered");
    return result ? result->space : dagda::heads::SpaceId{};
  }

  void commit(size_t node, std::vector<dagda::heads::RegisterOp> ops) {
    const auto written = call<dagda::RegisterEvidence>(
        world, [&](auto executor, auto done) { stores.api(node).registers().commit(space, std::move(ops), deadline, executor, done); });
    ASSERT_TRUE(written);
    ASSERT_TRUE(written->mutation.finished) << written->mutation.why;
  }

  // Steps the world until `done` holds, at most `bound` of real time.
  template <class Done>
  bool until(Done&& done, std::chrono::milliseconds bound = std::chrono::seconds(30)) {
    return dagda::test::run_paced(world, std::forward<Done>(done), bound);
  }

  // The loader's state and every state it told, for a failure's message.
  std::string describe() const {
    const auto text = [](const LoaderState& state) {
      return std::to_string(static_cast<int>(state.phase)) + "/" + std::to_string(state.failures) + (state.why.empty() ? "" : " (" + state.why + ")");
    };
    std::string out = "now " + text(loader->state()) + "; told";
    for (const auto& state : told.states) out += " " + text(state);
    return out;
  }

  bool holds(const std::string& id) {
    const auto now = loader->current();
    return now && now->records.contains(id);
  }

  World world;
  SimNodes nodes;
  dagda::test::SimStore stores;
  dannan::test::SteppedTime time;
  dagda::heads::SpaceId space{};
  Told told;
  std::unique_ptr<TenantLoader> loader;

 private:
  void make_loader(TenantLoaderOptions options) {
    loader = std::make_unique<TenantLoader>(stores.api(0), world.io.get_executor(), time,
                                            dannan::status::ScopedLogger(std::make_shared<dannan::status::NullSink>(), "aonbharr.tenants"), options,
                                            [this](const LoaderState& state, std::shared_ptr<const Tenants> snapshot) {
                                              told.states.push_back(state);
                                              if (told.snapshots.empty() || told.snapshots.back() != snapshot) told.snapshots.push_back(std::move(snapshot));
                                            });
  }
};

// Any member may restart with the others away: it serves the tenants it held.
TEST(NamesTenantLoader, LoadsWhatItHoldsWhenRestartedAlone) {
  Fixture fixture(3);
  fixture.commit(1, {dagda::heads::RegisterOp::put("acme", record(serving({"example.org"})))});
  fixture.loader->start();
  ASSERT_TRUE(fixture.until([&] { return fixture.holds("acme"); })) << fixture.describe();

  fixture.nodes.network().partition({{0}, {1, 2}});
  fixture.restart_first();
  ASSERT_EQ(fixture.loader->current(), nullptr);
  fixture.loader->start();
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::loaded; })) << fixture.describe();
  EXPECT_TRUE(fixture.holds("acme"));
}

TEST(NamesTenantLoader, LoadsTheRecordsAtStart) {
  Fixture fixture;
  fixture.commit(1, {dagda::heads::RegisterOp::put("acme", record(serving({"example.org", "www.example.org"}))),
                     dagda::heads::RegisterOp::put("other", record(serving({"other.net"}))), dagda::heads::RegisterOp::put("broken", bytes("not a record")),
                     dagda::heads::RegisterOp::put("Not_An_Id", record(serving({"bad.org"})))});
  EXPECT_EQ(fixture.loader->current(), nullptr);
  EXPECT_EQ(fixture.loader->state().phase, LoaderPhase::stopped);

  fixture.loader->start();
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::loaded; })) << fixture.describe();
  const auto now = fixture.loader->current();
  ASSERT_NE(now, nullptr);
  EXPECT_GT(now->at.generation, 0u);
  ASSERT_EQ(now->records.size(), 2u);
  EXPECT_EQ(now->records.at("acme"), serving({"example.org", "www.example.org"}));
  EXPECT_EQ(now->hosts.select("www.example.org"), std::optional<std::string>("acme"));
  EXPECT_EQ(now->hosts.select("other.net:443"), std::optional<std::string>("other"));
  EXPECT_EQ(now->hosts.select("bad.org"), std::nullopt);
  ASSERT_EQ(now->refused.size(), 2u);
  EXPECT_EQ(now->refused[0].key, "Not_An_Id");
  EXPECT_EQ(now->refused[1].key, "broken");
  EXPECT_FALSE(now->refused[1].why.empty());
  EXPECT_EQ(fixture.loader->state(), (LoaderState{LoaderPhase::loaded, 0, ""}));
  ASSERT_FALSE(fixture.told.snapshots.empty());
  EXPECT_EQ(fixture.told.snapshots.back(), now);
}

TEST(NamesTenantLoader, LoadsASpaceNothingWasWrittenTo) {
  Fixture fixture(1, {}, false);
  fixture.loader->start();
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::loaded; })) << fixture.describe();
  const auto now = fixture.loader->current();
  ASSERT_NE(now, nullptr);
  EXPECT_TRUE(now->records.empty());
  EXPECT_TRUE(now->refused.empty());
  EXPECT_EQ(now->hosts.select("example.org"), std::nullopt);
}

TEST(NamesTenantLoader, PagesALoadAtOneHead) {
  TenantLoaderOptions options;
  options.page_operations = 2;
  Fixture fixture(2, options);
  std::vector<dagda::heads::RegisterOp> ops;
  for (int i = 0; i < 7; ++i) ops.push_back(dagda::heads::RegisterOp::put("t" + std::to_string(i), record(serving({"t" + std::to_string(i) + ".org"}))));
  fixture.commit(1, std::move(ops));
  fixture.loader->start();
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::loaded; })) << fixture.describe();
  EXPECT_EQ(fixture.loader->current()->records.size(), 7u);
  // Only whole loads are told: no snapshot of part of the space.
  for (const auto& snapshot : fixture.told.snapshots) {
    if (snapshot) {
      EXPECT_EQ(snapshot->records.size(), 7u);
    }
  }
}

TEST(NamesTenantLoader, FollowsTheSpaceAndPublishesEachCatchUpWhole) {
  Fixture fixture;
  fixture.commit(
      1, {dagda::heads::RegisterOp::put("acme", record(serving({"example.org"}))), dagda::heads::RegisterOp::put("gone", record(serving({"gone.org"})))});
  fixture.loader->start();
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::loaded; })) << fixture.describe();
  const auto first = fixture.loader->current();

  // One commit adds, removes and changes: no snapshot holds part of it.
  fixture.commit(1, {dagda::heads::RegisterOp::put("acme", record(serving({"example.org", "moved.org"}))), dagda::heads::RegisterOp::remove("gone"),
                     dagda::heads::RegisterOp::put("new", record(serving({"new.org"})))});
  ASSERT_TRUE(fixture.until([&] { return fixture.holds("new"); }));
  const auto now = fixture.loader->current();
  EXPECT_GT(now->at, first->at);
  EXPECT_FALSE(now->records.contains("gone"));
  EXPECT_EQ(now->records.at("acme"), serving({"example.org", "moved.org"}));
  EXPECT_EQ(now->hosts.select("moved.org"), std::optional<std::string>("acme"));
  EXPECT_EQ(now->hosts.select("gone.org"), std::nullopt);
  for (const auto& snapshot : fixture.told.snapshots) {
    if (!snapshot || snapshot == first) continue;
    EXPECT_FALSE(snapshot->records.contains("gone"));
    EXPECT_TRUE(snapshot->records.contains("new"));
  }

  // A record that stops decoding is refused, its hosts served by nobody.
  fixture.commit(1, {dagda::heads::RegisterOp::put("acme", bytes("garbage"))});
  ASSERT_TRUE(fixture.until([&] { return !fixture.holds("acme"); }));
  ASSERT_EQ(fixture.loader->current()->refused.size(), 1u);
  EXPECT_EQ(fixture.loader->current()->refused[0].key, "acme");
  EXPECT_EQ(fixture.loader->current()->hosts.select("example.org"), std::nullopt);
}

TEST(NamesTenantLoader, FollowsAPeersWrite) {
  Fixture fixture(2);
  fixture.loader->start();
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::loaded; })) << fixture.describe();
  fixture.commit(1, {dagda::heads::RegisterOp::put("far", record(serving({"far.org"})))});
  ASSERT_TRUE(fixture.until([&] { return fixture.holds("far"); }));
  EXPECT_EQ(fixture.loader->current()->hosts.select("far.org"), std::optional<std::string>("far"));
}

TEST(NamesTenantLoader, ServesAHostTwoTenantsClaimFromNeither) {
  Fixture fixture;
  fixture.commit(
      1, {dagda::heads::RegisterOp::put("x", record(serving({"shared.org", "x.org"}))), dagda::heads::RegisterOp::put("y", record(serving({"shared.org"})))});
  fixture.loader->start();
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::loaded; })) << fixture.describe();
  const auto now = fixture.loader->current();
  EXPECT_EQ(now->hosts.select("shared.org"), std::nullopt);
  EXPECT_EQ(now->hosts.select("x.org"), std::optional<std::string>("x"));
  EXPECT_EQ(now->hosts.conflicts(), (std::vector<HostConflict>{{"shared.org", {"x", "y"}}}));
}

TEST(NamesTenantLoader, KeepsTheEarlierSnapshotWhileOverItsBound) {
  // Room for the two records, keys and values, and not a byte more.
  TenantLoaderOptions options;
  options.tenants_bytes = 2 * (1 + record(serving({"a.org"})).size());
  Fixture fixture(2, options);
  fixture.commit(1, {dagda::heads::RegisterOp::put("a", record(serving({"a.org"}))), dagda::heads::RegisterOp::put("b", record(serving({"b.org"})))});
  fixture.loader->start();
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::loaded; })) << fixture.describe();
  const auto within = fixture.loader->current();

  // A third record, refused or not, passes the bound: the earlier snapshot stays in force.
  fixture.commit(1, {dagda::heads::RegisterOp::put("c", bytes("garbage"))});
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::over_bound; }));
  EXPECT_EQ(fixture.loader->current(), within);
  EXPECT_FALSE(fixture.loader->state().why.empty());

  // Only a change to the records cures it.
  fixture.commit(1, {dagda::heads::RegisterOp::remove("a")});
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::loaded; })) << fixture.describe();
  const auto now = fixture.loader->current();
  EXPECT_FALSE(now->records.contains("a"));
  EXPECT_TRUE(now->records.contains("b"));
  ASSERT_EQ(now->refused.size(), 1u);
  EXPECT_EQ(now->refused[0].key, "c");
}

// nginx serves as many server blocks as it is given: no count of tenants bounds the set.
TEST(NamesTenantLoader, LoadsMoreTenantsThanAnyCount) {
  Fixture fixture(2, {});
  constexpr int count = 1500;
  for (int start = 0; start < count; start += 500) {
    std::vector<dagda::heads::RegisterOp> ops;
    for (int i = start; i < start + 500; ++i) {
      const std::string id = "t" + std::to_string(i);
      ops.push_back(dagda::heads::RegisterOp::put(id, record(serving({id + ".org"}))));
    }
    fixture.commit(1, std::move(ops));
  }
  fixture.loader->start();
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::loaded; })) << fixture.describe();
  const auto now = fixture.loader->current();
  EXPECT_EQ(now->records.size(), static_cast<std::size_t>(count));
  EXPECT_EQ(now->hosts.select("t1499.org"), std::optional<std::string>("t1499"));
}

TEST(NamesTenantLoader, RetriesAFailureOnTheInjectedTime) {
  // The space opened on a peer with options other than the defaults and written, so its head
  // records them: the loader's open is refused, every time, so each attempt fails.
  Fixture fixture(2, {}, false);
  auto other = test::peer_tenants_options();
  other.form.stamp = dagda::heads::StampKind::lamport;
  fixture.space = fixture.opened(1, other);
  fixture.commit(1, {dagda::heads::RegisterOp::put("acme", record(serving({"example.org"})))});

  fixture.loader->start();
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::retrying; }));
  EXPECT_EQ(fixture.loader->state().failures, 1u);
  // Refused for the options the head records, not for a second open on the node.
  EXPECT_FALSE(fixture.loader->state().why.empty());
  EXPECT_EQ(fixture.loader->state().why.find("open already"), std::string::npos) << fixture.loader->state().why;
  EXPECT_EQ(fixture.loader->current(), nullptr);

  // No second attempt while the injected time stands, however long the world runs.
  fixture.until([] { return false; }, std::chrono::milliseconds(300));
  EXPECT_EQ(fixture.loader->state().failures, 1u);

  // The first wait is one second; the second two.
  fixture.time.advance(std::chrono::seconds(1));
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().failures == 2; }));
  fixture.time.advance(std::chrono::seconds(1));
  fixture.until([] { return false; }, std::chrono::milliseconds(300));
  EXPECT_EQ(fixture.loader->state().failures, 2u);
  fixture.time.advance(std::chrono::seconds(1));
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().failures == 3; }));
  EXPECT_EQ(fixture.loader->state().phase, LoaderPhase::retrying);
}

// Two members changed the tenant while they were cut off from each other: it is served, and named with
// how many records it holds, until one write settles them.
TEST(NamesTenantLoader, NamesATenantThatHoldsTwoRecordsUntilTheyAreSettled) {
  Fixture fixture(3);
  fixture.commit(1, {dagda::heads::RegisterOp::put("acme", record(serving({"example.org"})))});
  const auto caught = call<dagda::CaughtUp>(fixture.world, [&](auto executor, auto done) {
    fixture.stores.api(2).heads().caught_up(fixture.space, dagda::heads::Freshness::fresh, deadline, executor, done);
  });
  ASSERT_TRUE(caught && caught->caught_up);
  fixture.nodes.network().partition({{0, 1}, {2}});
  fixture.commit(1, {dagda::heads::RegisterOp::put("acme", record(serving({"one.org"})))});
  fixture.commit(2, {dagda::heads::RegisterOp::put("acme", record(serving({"two.org"})))});
  fixture.nodes.network().heal();

  fixture.loader->start();
  ASSERT_TRUE(fixture.until(
      [&] {
        const auto now = fixture.loader->current();
        return now && !now->unsettled.empty();
      },
      std::chrono::seconds(120)))
      << fixture.describe();
  const auto now = fixture.loader->current();
  ASSERT_EQ(now->unsettled.size(), 1u);
  EXPECT_EQ(now->unsettled.front().id, "acme");
  EXPECT_EQ(now->unsettled.front().records, 2u);
  EXPECT_TRUE(now->records.contains("acme")) << "served meanwhile";

  auto read = call<dagda::RegisterRead>(
      fixture.world, [&](auto executor, auto done) { fixture.stores.api(0).registers().get(fixture.space, "acme", deadline, executor, done); });
  ASSERT_TRUE(read && read->value);
  read->value->siblings = std::move(read->siblings);
  const auto tokens = dagda::heads::RegisterMap::tokens(*read->value);
  ASSERT_EQ(tokens.size(), 2u);
  ASSERT_TRUE(fixture.until([&] {
    const auto settled = call<dagda::RegisterEvidence>(fixture.world, [&](auto executor, auto done) {
      fixture.stores.api(1).registers().commit(
          fixture.space, {dagda::heads::RegisterOp::put("acme", record(serving({"one.org"})), {}, {}, dagda::heads::RegisterExpect::settling(tokens))},
          deadline, executor, done);
    });
    return settled && settled->mutation.finished;
  })) << "once this member holds both";
  EXPECT_TRUE(fixture.until([&] { return fixture.loader->current()->unsettled.empty(); })) << fixture.describe();
  EXPECT_EQ(fixture.loader->current()->hosts.select("one.org"), std::optional<std::string>("acme"));
  EXPECT_EQ(fixture.loader->current()->hosts.select("two.org"), std::nullopt);
}

// An open that outlives its deadline may yet land, and a space opens once on a node, so every later
// open is refused: the tenants are loaded all the same.
TEST(NamesTenantLoader, LoadsASpaceThatIsOpenAlready) {
  Fixture fixture;
  (void)fixture.opened(0, test::peer_tenants_options());
  fixture.commit(1, {dagda::heads::RegisterOp::put("acme", record(serving({"example.org"})))});
  fixture.loader->start();
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::loaded; })) << fixture.describe();
  EXPECT_TRUE(fixture.until([&] { return fixture.holds("acme"); }));
}

TEST(NamesTenantLoader, TellsNothingAfterStop) {
  Fixture fixture;
  fixture.loader->start();
  ASSERT_TRUE(fixture.until([&] { return fixture.loader->state().phase == LoaderPhase::loaded; })) << fixture.describe();
  fixture.loader->stop();
  EXPECT_EQ(fixture.loader->state().phase, LoaderPhase::stopped);
  const auto told = fixture.told.states.size();
  const auto held = fixture.loader->current();

  fixture.commit(1, {dagda::heads::RegisterOp::put("late", record(serving({"late.org"})))});
  fixture.until([] { return false; }, std::chrono::milliseconds(500));
  EXPECT_EQ(fixture.told.states.size(), told);
  EXPECT_EQ(fixture.loader->current(), held);
}

}  // namespace
}  // namespace aonbharr::names
