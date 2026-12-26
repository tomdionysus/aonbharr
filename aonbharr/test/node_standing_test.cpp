//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// TODO/2026-12-26-cluster-conformance.md, "Founding", and the cluster design's 4.3: a node that waits to
// be founded says so and takes no work; one that holds files serves them whatever its standing.

#include <gtest/gtest.h>

#include <string>

#include "aonbharr/node/standing.h"

namespace aonbharr::node {
namespace {

using dannan::status::Health;

TEST(NodeStanding, ANodeNotFoundedWaitsAndSaysSo) {
  const auto judged = judge({.not_founded = true});
  EXPECT_EQ(judged.health, Health::not_ready);
  EXPECT_TRUE(judged.why.starts_with("waiting, not founded")) << judged.why;
  EXPECT_EQ(judge({.stranger = true}).health, Health::not_ready);
  EXPECT_EQ(judge({.joining = true}).health, Health::not_ready);
}

TEST(NodeStanding, OldStoresAreServedWhileTheFoundingIsWaitedFor) {
  const auto judged = judge({.unfounded = true});
  EXPECT_EQ(judged.health, Health::degraded);
  EXPECT_TRUE(judged.why.starts_with("waiting, not founded")) << judged.why;
}

TEST(NodeStanding, OnlyAMemberWithNothingAmissIsReady) {
  const auto whole = judge({.member = true});
  EXPECT_EQ(whole.health, Health::ready);
  EXPECT_TRUE(whole.why.empty());
  EXPECT_EQ(judge({.member = true, .cut_off = true}).health, Health::degraded);
  EXPECT_EQ(judge({.member = true, .stores_lost = true}).health, Health::degraded);
  EXPECT_EQ(judge({.member = true, .store_unavailable = true}).health, Health::degraded);
  EXPECT_EQ(judge({.member = true, .restored = true}).health, Health::degraded);
  EXPECT_EQ(judge({.member = true, .leaving = true}).health, Health::degraded);
  EXPECT_EQ(judge({.former = true}).health, Health::degraded);
  EXPECT_EQ(judge({.retired = true}).health, Health::not_ready);
  EXPECT_EQ(judge({}).health, Health::not_ready);
}

TEST(NodeStanding, EachThingAmissIsNamed) {
  const auto judged = judge({.member = true, .cut_off = true, .stores_lost = true});
  EXPECT_NE(judged.why.find("cut off"), std::string::npos) << judged.why;
  EXPECT_NE(judged.why.find("lost"), std::string::npos) << judged.why;
}

}  // namespace
}  // namespace aonbharr::node
