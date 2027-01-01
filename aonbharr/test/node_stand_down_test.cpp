//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The operator's word that a dead member has gone (node/stand_down.h; Tom, 2026-12-22): `aonbharrd
// stand-down` leaves it for the daemon, which alone holds the agreed roster, and the daemon stands
// the member down with Dannan's stand_down when it is started or reloaded. Each outcome is said, and
// the word is taken up once: its file goes, unless the state device failed. A word refused, for a
// member heard within dead_after, is not kept to be done later of its own accord.

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "aonbharr/node/stand_down.h"
#include "dannan/status/log.h"
#include "dannan/test/fixtures/sim/disk.h"
#include "dannan/test/fixtures/sim/world.h"

namespace aonbharr::node {
namespace {

namespace sim = dannan::test::sim;
using dannan::identity::NodeId;
using dannan::membership::StandDown;
using Outcome = dannan::membership::StandDown::Outcome;

const dannan::storage::Path directory = "/var/lib/aonbharr/stand-down.d";

NodeId node(uint8_t last) {
  NodeId id;
  id.bytes[15] = last;
  return id;
}

class NodeStandDown : public ::testing::Test {
 protected:
  std::vector<std::string> waiting() {
    std::vector<std::string> out;
    const auto listed = disk.list(directory);
    if (listed.ok())
      for (const auto& entry : listed.value()) out.push_back(entry.name);
    return out;
  }
  // Stands down each with `outcome`, recording whom it was asked of.
  std::vector<std::string> take_up(Outcome outcome) {
    return take_up_stand_downs(
        directory, disk,
        [this, outcome](const NodeId& id) {
          asked.push_back(id);
          StandDown out;
          out.outcome = outcome;
          if (outcome == Outcome::stood_down) out.silent_for = std::chrono::minutes(12);
          return out;
        },
        log);
  }

  sim::World world{5};
  sim::Disk disk{world.random};
  dannan::status::ScopedLogger log{std::make_shared<dannan::status::NullSink>(), "aonbharr.node"};
  std::vector<NodeId> asked;
};

TEST_F(NodeStandDown, TheWordIsLeftAsTheMembersId) {
  const auto left = leave_stand_down(node(3), directory, disk);
  EXPECT_EQ(left, directory / dannan::identity::to_string(node(3)));
  EXPECT_EQ(waiting(), std::vector<std::string>{dannan::identity::to_string(node(3))});
  // Left twice, it is one word.
  EXPECT_EQ(leave_stand_down(node(3), directory, disk), left);
  EXPECT_EQ(waiting().size(), 1u);
}

TEST_F(NodeStandDown, TheDaemonStandsTheMemberDownAndSaysWhatRemains) {
  (void)leave_stand_down(node(3), directory, disk);
  const auto said = take_up(Outcome::stood_down);
  EXPECT_EQ(asked, std::vector<NodeId>{node(3)});
  ASSERT_EQ(said.size(), 1u);
  EXPECT_NE(said[0].find("is stood down here"), std::string::npos) << said[0];
  EXPECT_NE(said[0].find("720 s"), std::string::npos) << said[0];
  EXPECT_NE(said[0].find("every other live member"), std::string::npos) << said[0];
  EXPECT_TRUE(waiting().empty());
  EXPECT_TRUE(take_up(Outcome::stood_down).empty()) << "taken up once";
  EXPECT_EQ(asked.size(), 1u);
}

// Each is said and its file goes: a refusal is not done later of its own accord.
TEST_F(NodeStandDown, EveryOtherOutcomeIsSaidAndTheWordGoes) {
  for (const auto& [outcome, words] : std::vector<std::pair<Outcome, std::string>>{
           {Outcome::already_stood_down, "already"}, {Outcome::not_a_member, "not a member"}, {Outcome::reachable, "dead_after"}}) {
    (void)leave_stand_down(node(3), directory, disk);
    const auto said = take_up(outcome);
    ASSERT_EQ(said.size(), 1u);
    EXPECT_NE(said[0].find(words), std::string::npos) << said[0];
    EXPECT_TRUE(waiting().empty()) << words;
  }
}

TEST_F(NodeStandDown, ThisNodeIsNotStoodDown) {
  (void)leave_stand_down(node(1), directory, disk);
  const auto said = take_up_stand_downs(directory, disk, [](const NodeId&) -> StandDown { throw std::invalid_argument("this node"); }, log);
  ASSERT_EQ(said.size(), 1u);
  EXPECT_NE(said[0].find("this node"), std::string::npos) << said[0];
  EXPECT_TRUE(waiting().empty());
}

// The state device failed: the word stays, and is tried again at the next reload.
TEST_F(NodeStandDown, AWordNotWrittenStays) {
  (void)leave_stand_down(node(3), directory, disk);
  const auto said = take_up_stand_downs(directory, disk, [](const NodeId&) -> StandDown { throw std::runtime_error("the state device"); }, log);
  ASSERT_EQ(said.size(), 1u);
  EXPECT_NE(said[0].find("stays"), std::string::npos) << said[0];
  EXPECT_EQ(waiting().size(), 1u);
}

// What is not a member's id is not the command's, and is left alone.
TEST_F(NodeStandDown, AFileThatNamesNoMemberIsLeftAlone) {
  ASSERT_TRUE(disk.make_directories(directory).ok());
  ASSERT_TRUE(disk.open(directory / "notes.txt", dannan::storage::OpenMode::creating(true)).ok());
  const auto said = take_up(Outcome::stood_down);
  ASSERT_EQ(said.size(), 1u);
  EXPECT_NE(said[0].find("not a node's id"), std::string::npos) << said[0];
  EXPECT_TRUE(asked.empty());
  EXPECT_EQ(waiting().size(), 1u);
}

TEST_F(NodeStandDown, NothingLeftIsNothingSaid) { EXPECT_TRUE(take_up(Outcome::stood_down).empty()); }

}  // namespace
}  // namespace aonbharr::node
