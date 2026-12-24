//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// Every member of the agreed roster is asked what it holds of a tenant's record
// (names/tenant_witness.h), over simulated nodes: each answers for itself and no older than the
// question; one that does not answer is named; rosters that differ are told apart; and nobody outside
// the agreed roster is answered. A member stood down is not asked, members that do not agree on it are
// named, and one that comes back is asked again (Tom, 2026-12-22).

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant_entry.h"
#include "aonbharr/names/tenant_loader.h"
#include "aonbharr/names/tenant_witness.h"
#include "aonbharr/test/fixtures/tenants_space.h"
#include "dagda/test/fixtures/sim_nodes.h"

namespace aonbharr::names {
namespace {

namespace sim = dannan::test::sim;
using std::chrono::milliseconds;
using std::chrono::seconds;

constexpr milliseconds deadline{10000};

// Three simulated stores, the tenants' space open on each and a witness beside it.
class NamesTenantWitness : public ::testing::Test {
 protected:
  NamesTenantWitness() : nodes(world, 3, faults(), 0, 0, false) {
    auto prepare = nodes.prepare;
    nodes.prepare = [prepare](size_t i, dannan::Node& node) {
      if (prepare) prepare(i, node);
      TenantWitness::add_route(node.context().routes());
    };
    nodes.start_all();
    EXPECT_TRUE(until([&] { return acquainted(); }));
    for (size_t i = 0; i < nodes.size(); ++i) {
      const auto opened = call<dagda::SpaceOpened>(
          [&](auto executor, auto done) { stores.api(i).registers().open(tenants_space, test::peer_tenants_options(), deadline, executor, done); });
      EXPECT_TRUE(opened && opened->opened);
      auto& context = nodes.node(i).context();
      witnesses.push_back(std::make_unique<TenantWitness>(stores.api(i), context.nodes(), context.routes(), world.io.get_executor(), deadline));
    }
  }
  ~NamesTenantWitness() override {
    for (auto& one : witnesses) one->stop();
  }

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
  template <class T, class Start>
  std::optional<T> call(Start&& start) {
    auto result = std::make_shared<std::optional<T>>();
    start(world.io.get_executor(), [result](T value) { *result = std::move(value); });
    if (!until([&] { return result->has_value(); })) return std::nullopt;
    return *result;
  }
  TenantAsked ask(size_t from) {
    auto got = call<TenantAsked>([&](auto executor, auto done) { witnesses[from]->ask("acme", executor, done); });
    EXPECT_TRUE(got);
    return got.value_or(TenantAsked{});
  }
  // A stand-down is refused while the member was heard within dead_after; its outcome once that is past.
  dannan::membership::StandDown::Outcome stand_down(size_t on, size_t member) {
    using Outcome = dannan::membership::StandDown::Outcome;
    Outcome outcome = Outcome::reachable;
    EXPECT_TRUE(until(
        [&] {
          outcome = nodes.node(on).context().nodes().stand_down(nodes.id(member)).outcome;
          return outcome != Outcome::reachable;
        },
        seconds(300)));
    return outcome;
  }
  void write(size_t on, const std::string& value) {
    const auto space = stores.api(on).heads().id_of(tenants_space);
    const auto done = call<dagda::RegisterEvidence>([&](auto executor, auto ended) {
      stores.api(on).registers().commit(space, {dagda::heads::RegisterOp::put("acme", dagda::store::Bytes(value.begin(), value.end()))}, deadline, executor,
                                        ended);
    });
    ASSERT_TRUE(done && done->mutation.finished);
  }

  sim::World world{11};
  sim::SimNodes nodes;
  dagda::test::SimStore stores{nodes};
  std::vector<std::unique_ptr<TenantWitness>> witnesses;
};

TEST_F(NamesTenantWitness, EveryMemberAnswersForItself) {
  auto none = ask(0);
  EXPECT_EQ(none.failed, "");
  EXPECT_EQ(none.answers.peers.size(), 2u);
  EXPECT_EQ(disagreement(none.answers), "") << "none holds a record";
  EXPECT_FALSE(none.record);

  // Written on another node, and asked for at once: a commit is finished before its peers hold it.
  ASSERT_NO_FATAL_FAILURE(write(1, "a record"));
  const auto held = ask(1);
  ASSERT_TRUE(held.record);
  EXPECT_EQ(std::string(held.record->value.begin(), held.record->value.end()), "a record");
  EXPECT_EQ(held.answers.peers.size(), 2u);
  EXPECT_EQ(disagreement(held.answers), "");
  ASSERT_TRUE(held.answers.own.held);
  EXPECT_EQ(*held.answers.own.held, digest_of(*held.record));
}

TEST_F(NamesTenantWitness, AMemberThatIsAwayIsNamed) {
  nodes.network().partition({{0, 1}, {2}});
  const auto at_once = ask(0);  // the roster still has it
  EXPECT_EQ(at_once.answers.silent.count(nodes.id(2)), 1u) << disagreement(at_once.answers);
  ASSERT_TRUE(until([&] { return nodes.node(0).context().nodes().active().size() == 2; }, seconds(120)));
  const auto later = ask(0);  // the roster has dropped it, and the agreed roster has not
  EXPECT_EQ(later.answers.silent.count(nodes.id(2)), 1u) << disagreement(later.answers);
  EXPECT_EQ(later.answers.silent.size(), 1u);
}

// The agreed roster is each node's own.
TEST_F(NamesTenantWitness, RostersThatDifferAreToldApart) {
  ASSERT_TRUE(nodes.node(1).context().nodes().retire(nodes.id(2)));
  const auto why = disagreement(ask(0).answers);
  EXPECT_NE(why.find("agreed roster"), std::string::npos) << why;
  EXPECT_NE(why.find(dannan::identity::to_string(nodes.id(1))), std::string::npos) << why;
  EXPECT_EQ(why.find(dannan::identity::to_string(nodes.id(2))), std::string::npos) << why;
}

TEST_F(NamesTenantWitness, NobodyOutsideTheAgreedRosterIsAnswered) {
  ASSERT_TRUE(nodes.node(1).context().nodes().retire(nodes.id(0)));
  const auto asked = ask(0);
  ASSERT_EQ(asked.answers.silent.count(nodes.id(1)), 1u) << disagreement(asked.answers);
  EXPECT_NE(asked.answers.silent.at(nodes.id(1)).find("not in this node's agreed roster"), std::string::npos);
  EXPECT_EQ(asked.answers.peers.count(nodes.id(2)), 1u);
}

// Cut off, a node cannot know it has caught up, and says whom it did not hear from rather than lag.
TEST_F(NamesTenantWitness, ANodeCutOffNamesThePeersItDidNotHear) {
  nodes.network().partition({{0, 1}, {2}});
  const auto asked = ask(2);  // the roster still has them
  EXPECT_FALSE(asked.answers.own.current);
  EXPECT_EQ(asked.answers.own.unheard, (std::set<dannan::identity::NodeId>{nodes.id(0), nodes.id(1)})) << disagreement(asked.answers);
  EXPECT_TRUE(asked.answers.own.lags.empty());
}

TEST_F(NamesTenantWitness, AMemberStoodDownEverywhereIsNotAsked) {
  nodes.network().partition({{0, 1}, {2}});
  EXPECT_EQ(stand_down(0, 2), dannan::membership::StandDown::Outcome::stood_down);
  EXPECT_EQ(stand_down(1, 2), dannan::membership::StandDown::Outcome::stood_down);
  const auto asked = ask(0);
  EXPECT_EQ(asked.answers.silent.size(), 0u) << disagreement(asked.answers);
  EXPECT_EQ(asked.answers.peers.size(), 1u);
  EXPECT_EQ(asked.answers.own.departed, (std::set<dannan::identity::NodeId>{nodes.id(2)}));
  EXPECT_EQ(disagreement(asked.answers), "");
}

TEST_F(NamesTenantWitness, AMemberStoodDownOnlyHereNamesThoseThatHaveNot) {
  nodes.network().partition({{0, 1}, {2}});
  EXPECT_EQ(stand_down(0, 2), dannan::membership::StandDown::Outcome::stood_down);
  const auto here = disagreement(ask(0).answers);
  EXPECT_NE(here.find("stand-down"), std::string::npos) << here;
  EXPECT_NE(here.find("and not on " + dannan::identity::to_string(nodes.id(1))), std::string::npos) << here;
  // Asked from the member that has not, the same: not that the stood-down member is silent.
  const auto there = disagreement(ask(1).answers);
  EXPECT_NE(there.find("and not on this node"), std::string::npos) << there;
}

TEST_F(NamesTenantWitness, AMemberBackFromStandingDownIsAskedAgain) {
  nodes.network().partition({{0, 1}, {2}});
  EXPECT_EQ(stand_down(0, 2), dannan::membership::StandDown::Outcome::stood_down);
  EXPECT_EQ(stand_down(1, 2), dannan::membership::StandDown::Outcome::stood_down);
  // Asked while it is stood down, so that a skip that outlives the standing down is seen.
  const auto while_gone = ask(0);
  EXPECT_EQ(while_gone.answers.peers.size(), 1u) << disagreement(while_gone.answers);
  EXPECT_EQ(while_gone.answers.peers.count(nodes.id(2)), 0u);
  nodes.network().heal();
  ASSERT_TRUE(until(
      [&] {
        return acquainted() && nodes.node(0).context().nodes().partition().departed.empty() && nodes.node(1).context().nodes().partition().departed.empty();
      },
      seconds(120)));
  const auto asked = ask(0);
  EXPECT_EQ(asked.answers.peers.size(), 2u) << disagreement(asked.answers);
  EXPECT_TRUE(asked.answers.own.departed.empty());
}

TEST_F(NamesTenantWitness, AWitnessThatHasStoppedIsSilent) {
  witnesses[1]->stop();
  EXPECT_EQ(ask(0).answers.silent.count(nodes.id(1)), 1u);
}

}  // namespace
}  // namespace aonbharr::names
