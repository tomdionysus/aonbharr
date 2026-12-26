//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The cluster design, 3.7: any node finishes what another began, and a claim that waited is asked for again
// when it can be decided. It is woken and never polls; many wakes are one pass, and one pass is in hand at a
// time (law 4); a failure is tried again by the one policy on injected time (discipline 2).

#include <gtest/gtest.h>

#include <boost/asio/io_context.hpp>
#include <chrono>
#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "aonbharr/names/claim_keeper.h"
#include "aonbharr/test/fixtures/fake_claim_keys.h"
#include "aonbharr/test/fixtures/fake_tenant_space.h"
#include "dannan/test/fixtures/recording_sink.h"
#include "dannan/test/fixtures/stepped_time.h"

namespace aonbharr::names {
namespace {

using dannan::status::LogLevel;
using std::chrono::milliseconds;
using std::chrono::seconds;

constexpr TenantIdentity acme = {1};
constexpr TenantIdentity bolt = {2};

class NamesClaimKeeper : public ::testing::Test {
 protected:
  void run() {
    io.restart();
    io.run();
  }
  void pass(milliseconds time) {
    clock.advance(time);
    run();
  }
  void wake() {
    keeper.wake();
    run();
  }
  // As a write made on another node arrives.
  void add(const TenantIdentity& identity, const std::string& name) {
    NamedTenant wanted;
    wanted.name = name;
    for (const auto& [key, value] : make_tenant(identity, wanted)) space.entries.insert_or_assign(key, value);
  }
  bool has(const std::string& key, const TenantIdentity& identity) const {
    const auto holders = keys.holders();
    const auto it = holders.find(key);
    return it != holders.end() && it->second == identity;
  }

  double drawn = 0.0;
  boost::asio::io_context io;
  dannan::test::SteppedTime clock;
  std::shared_ptr<dannan::test::RecordingSink> log = std::make_shared<dannan::test::RecordingSink>();
  fixtures::FakeTenantSpace space;
  fixtures::FakeClaimKeys keys;
  TenantClaiming claiming{space, keys};
  ClaimKeeper keeper{claiming, io.get_executor(), clock, [this] { return drawn; }, dannan::status::ScopedLogger(log, "aonbharr.claims")};
};

TEST_F(NamesClaimKeeper, AWakeIsOnePassAfterAWhileAndNothingFollowsIt) {
  add(acme, "acme");
  wake();
  pass(milliseconds(500));
  wake();
  wake();
  pass(milliseconds(1499));
  EXPECT_EQ(keys.reads, 0U) << "too soon: the node that made the change is to be done first";
  pass(milliseconds(1));
  EXPECT_EQ(keys.reads, 1U) << "2 s after the first wake, the later ones putting nothing off";
  EXPECT_TRUE(has("name/acme", acme));
  pass(seconds(3600));
  EXPECT_EQ(keys.reads, 1U) << "it polls";
}

TEST_F(NamesClaimKeeper, NodesWokenTogetherGoAtTimesOfTheirOwn) {
  drawn = 0.5;
  wake();
  pass(milliseconds(1499));
  EXPECT_EQ(keys.reads, 0U);
  pass(milliseconds(1));
  EXPECT_EQ(keys.reads, 1U);
}

// The change came after the pass had read the tenants.
TEST_F(NamesClaimKeeper, AChangeDuringAPassHasAnotherAfterIt) {
  add(acme, "acme");
  keys.before = [&](const std::string& key) {
    if (key != "name/acme") return;
    add(bolt, "bolt");
    keeper.wake();
    keeper.wake();
  };
  wake();
  pass(seconds(2));
  EXPECT_TRUE(has("name/acme", acme));
  EXPECT_FALSE(has("name/bolt", bolt));
  pass(seconds(2));
  EXPECT_TRUE(has("name/bolt", bolt));
  EXPECT_EQ(keys.reads, 2U);
}

TEST_F(NamesClaimKeeper, WhatCouldNotBeDecidedIsTriedAgainAndLoggedOnce) {
  add(acme, "acme");
  keys.cut_off = true;
  wake();
  pass(seconds(2));
  EXPECT_EQ(keys.reads, 1U);
  pass(milliseconds(4999));
  EXPECT_EQ(keys.reads, 1U);
  pass(milliseconds(1));
  EXPECT_EQ(keys.reads, 2U);
  pass(seconds(5));
  EXPECT_EQ(keys.reads, 2U) << "it backs off";
  EXPECT_EQ(log->count(LogLevel::warn, "name/acme: no majority; retrying"), 1U);
  EXPECT_EQ(log->lines(LogLevel::warn).size(), 1U);

  keys.cut_off = false;
  pass(seconds(300));
  EXPECT_TRUE(has("name/acme", acme));
  EXPECT_EQ(log->count(LogLevel::info, "settled after 2 failures"), 1U);
  pass(seconds(3600));
  EXPECT_EQ(keys.reads, 3U);
}

TEST_F(NamesClaimKeeper, TheMembersBackWithinReachBringThePassForward) {
  add(acme, "acme");
  keys.cut_off = true;
  wake();
  pass(seconds(2));
  for (int failed = 1; failed < 5; ++failed) pass(seconds(300));
  const auto before = keys.reads;
  keys.cut_off = false;
  wake();
  pass(seconds(2));
  EXPECT_EQ(keys.reads, before + 1);
  EXPECT_TRUE(has("name/acme", acme));
  pass(seconds(3600));
  EXPECT_EQ(keys.reads, before + 1) << "the retry it was brought forward from is gone";
}

TEST_F(NamesClaimKeeper, StoppedItStartsNothing) {
  add(acme, "acme");
  wake();
  keeper.stop();
  keeper.stop();
  pass(seconds(2));
  wake();
  pass(seconds(300));
  EXPECT_EQ(keys.reads, 0U);
}

TEST_F(NamesClaimKeeper, StoppedDuringAPassItMakesNoOther) {
  add(acme, "acme");
  keys.cut_off = true;
  keys.before = [&](const std::string&) { keeper.stop(); };
  wake();
  pass(seconds(2));
  pass(seconds(300));
  EXPECT_EQ(keys.reads, 1U);
}

}  // namespace
}  // namespace aonbharr::names
