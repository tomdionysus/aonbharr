//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The cluster design, 3.7 (R20), and TODO/2026-12-26-cluster-conformance.md, "Tenants": a name is accepted
// now and confirmed when it is decided, the first decided first; each claim is decided by itself, and any
// node gives one up that its tenant no longer asks for, by a compare with the claim it read.

#include <gtest/gtest.h>

#include <boost/asio/io_context.hpp>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant_claiming.h"
#include "aonbharr/test/fixtures/fake_claim_keys.h"
#include "aonbharr/test/fixtures/fake_tenant_space.h"

namespace aonbharr::names {
namespace {

constexpr TenantIdentity own = {1};
constexpr TenantIdentity other = {2};

NamedTenant acme(std::vector<std::string> hosts, std::string name = "acme") {
  NamedTenant out;
  out.name = std::move(name);
  out.record.hosts = std::move(hosts);
  return out;
}

using Keys = std::vector<std::string>;
using Holders = std::map<std::string, TenantIdentity>;
using States = std::map<std::string, ClaimState>;

struct Claiming {
  explicit Claiming(TenantClaimingOptions options = {}) : claiming(space, keys, options) {}

  // Makes the tenant so, or changes it, as any node's write that has reached this one.
  void write(const TenantIdentity& identity, const NamedTenant& wanted) {
    const bool here = space.entries.contains(identity_text(identity) + "/made");
    for (const auto& [key, value] : here ? change_tenant(identity, space.entries, wanted) : make_tenant(identity, wanted))
      space.entries.insert_or_assign(key, value);
  }
  template <class Ask>
  ClaimsSettled only(Ask ask) {
    std::vector<ClaimsSettled> answers;
    ask([&](ClaimsSettled settled) { answers.push_back(std::move(settled)); });
    EXPECT_TRUE(answers.empty()) << "answered inline";
    io.restart();
    io.run();
    EXPECT_EQ(answers.size(), 1U);
    return answers.empty() ? ClaimsSettled{} : answers.front();
  }
  ClaimsSettled settle(const TenantIdentity& identity = own) {
    return only([&](auto done) { claiming.settle(identity, io.get_executor(), std::move(done)); });
  }
  ClaimsSettled settle_all() {
    return only([&](auto done) { claiming.settle_all(io.get_executor(), std::move(done)); });
  }

  TenantsStanding look(std::optional<TenantIdentity> identity = std::nullopt) {
    std::vector<TenantsStanding> answers;
    claiming.look(identity, io.get_executor(), [&](TenantsStanding standing) { answers.push_back(std::move(standing)); });
    EXPECT_TRUE(answers.empty()) << "answered inline";
    io.restart();
    io.run();
    EXPECT_EQ(answers.size(), 1U);
    return answers.empty() ? TenantsStanding{} : answers.front();
  }

  boost::asio::io_context io;
  fixtures::FakeTenantSpace space;
  fixtures::FakeClaimKeys keys;
  TenantClaiming claiming;
};

TEST(NamesTenantClaiming, ANewTenantHasItsNameAndHostsOnceTheyAreDecided) {
  Claiming here;
  here.write(own, acme({"example.org", "www.example.org"}));
  const auto settled = here.settle();
  EXPECT_EQ(settled.states,
            (States{{"host/example.org", ClaimState::confirmed}, {"host/www.example.org", ClaimState::confirmed}, {"name/acme", ClaimState::confirmed}}));
  EXPECT_EQ(here.keys.held.at("host/example.org"), (ClaimRecord{own, "made", {1}})) << "it names the entry that asked";
  EXPECT_FALSE(settled.again);

  here.keys.asked.clear();
  EXPECT_EQ(here.settle().states, settled.states);
  EXPECT_TRUE(here.keys.asked.empty()) << "what it has is not asked for again";
}

TEST(NamesTenantClaiming, TheFirstDecidedHasAHostAndTheOtherTenantKeepsTheRest) {
  Claiming here;
  here.write(own, acme({"example.org", "shared.org"}));
  here.keys.before = [&](const std::string& key) {
    if (key == "host/shared.org") here.keys.hold(key, other);  // decided after our reading
  };
  const auto settled = here.settle();
  EXPECT_EQ(settled.states,
            (States{{"host/example.org", ClaimState::confirmed}, {"host/shared.org", ClaimState::taken_by_another}, {"name/acme", ClaimState::confirmed}}));
  EXPECT_EQ(here.keys.held.at("host/shared.org").identity, other);
}

TEST(NamesTenantClaiming, CutOffEachClaimWaitsAndIsConfirmedAfterTheHeal) {
  Claiming here;
  here.write(own, acme({"example.org"}));
  here.keys.cut_off = true;
  for (const bool unreadable : {false, true}) {
    here.keys.unreadable = unreadable;
    const auto waiting = here.settle();
    EXPECT_EQ(waiting.states, (States{{"host/example.org", ClaimState::waiting}, {"name/acme", ClaimState::waiting}}));
    EXPECT_TRUE(waiting.again);
    EXPECT_FALSE(waiting.why.empty());
  }

  here.keys.cut_off = here.keys.unreadable = false;
  EXPECT_EQ(here.settle().states, (States{{"host/example.org", ClaimState::confirmed}, {"name/acme", ClaimState::confirmed}}));
}

TEST(NamesTenantClaiming, AnAnswerThatWasLostIsWaitingAndAskingAgainTells) {
  Claiming here;
  here.write(own, acme({"dropped.org"}));
  here.keys.hold("host/dropped.org", own);
  here.write(own, acme({}));
  here.keys.lose_answers = true;
  const auto lost = here.settle();
  EXPECT_EQ(lost.states, (States{{"name/acme", ClaimState::waiting}}));
  EXPECT_EQ(lost.kept, (Keys{"host/dropped.org"}));
  EXPECT_TRUE(lost.again);

  here.keys.lose_answers = false;
  const auto again = here.settle();
  EXPECT_EQ(again.states, (States{{"name/acme", ClaimState::confirmed}}));
  EXPECT_TRUE(again.kept.empty());
  EXPECT_FALSE(again.again);
}

TEST(NamesTenantClaiming, ALookSaysWhereEachClaimStandsAndDecidesNothing) {
  Claiming here;
  here.write(own, acme({"example.org", "shared.org"}));
  here.write(other, acme({}, "bolt"));
  here.keys.hold("host/example.org", own);
  here.keys.hold("host/shared.org", other);
  here.keys.hold("name/bolt", other);
  const auto stood = here.look();
  EXPECT_TRUE(stood.answered);
  EXPECT_EQ(stood.here.tenants.size(), 2U);
  EXPECT_EQ(stood.states.at(own),
            (States{{"host/example.org", ClaimState::confirmed}, {"host/shared.org", ClaimState::taken_by_another}, {"name/acme", ClaimState::waiting}}));
  EXPECT_EQ(stood.states.at(other), (States{{"name/bolt", ClaimState::confirmed}}));
  EXPECT_TRUE(here.keys.asked.empty());
  EXPECT_TRUE(here.space.writes.empty());

  const auto one = here.look(own);
  EXPECT_EQ(one.here.tenants.size(), 2U);
  EXPECT_EQ(one.states, (std::map<TenantIdentity, States>{{own, stood.states.at(own)}}));
}

// A look and a settling say the same of one claim: it is had only by the entry that asks for it now.
TEST(NamesTenantClaiming, ALookCallsAHostTakenBackWaitingUntilItIsClaimedAgain) {
  Claiming here;
  here.write(own, acme({"example.org"}));
  here.settle();
  here.write(own, acme({}));
  here.write(own, acme({"example.org"}));
  EXPECT_EQ(here.look().states.at(own).at("host/example.org"), ClaimState::waiting);
  EXPECT_EQ(here.settle().states.at("host/example.org"), ClaimState::confirmed);
  EXPECT_EQ(here.look().states.at(own).at("host/example.org"), ClaimState::confirmed);
}

TEST(NamesTenantClaiming, ALookThatCannotReadTheClaimsSaysTheyWaitAndOneWithoutTheTenantsSaysNothing) {
  Claiming here;
  here.write(own, acme({"example.org"}));
  here.settle();
  here.keys.unreadable = true;
  const auto unclaimed = here.look();
  EXPECT_TRUE(unclaimed.answered);
  EXPECT_EQ(unclaimed.states.at(own), (States{{"host/example.org", ClaimState::waiting}, {"name/acme", ClaimState::waiting}}));
  EXPECT_EQ(unclaimed.why.size(), 1U);

  here.keys.unreadable = false;
  here.space.unreadable = true;
  const auto nothing = here.look();
  EXPECT_FALSE(nothing.answered);
  EXPECT_TRUE(nothing.here.tenants.empty());
  EXPECT_TRUE(nothing.states.empty());
  EXPECT_FALSE(nothing.why.empty());
}

TEST(NamesTenantClaiming, AClaimIsGivenUpOnlyWhereTheChangeThatDroppedItIsHere) {
  Claiming here;
  here.write(own, acme({"a.org", "b.org"}));
  here.write(own, acme({"b.org"}));
  here.keys.hold("host/a.org", own);
  here.keys.hold("host/b.org", own);
  here.keys.hold("host/c.org", other);
  here.keys.hold("host/d.org", own, "host/d.org");  // another node added it, and this one has not heard
  here.keys.hold("host/e.org", own, "made", 2);     // the same, by a later version of what is here
  here.keys.hold("name/acme", own);
  const auto settled = here.settle();
  EXPECT_EQ(settled.kept, (Keys{"host/d.org", "host/e.org"}));
  EXPECT_EQ(here.keys.asked, (Keys{"host/a.org"}));
  EXPECT_FALSE(settled.again) << "what is missing here wakes the caller when it comes";
}

// Another node takes the name back between the reading and the compare.
TEST(NamesTenantClaiming, AClaimWrittenSinceItWasReadIsLeft) {
  Claiming here;
  here.write(own, acme({"a.org"}));
  here.write(own, acme({}));
  here.keys.hold("host/a.org", own);
  here.keys.hold("name/acme", own);
  here.keys.before = [&](const std::string& key) { here.keys.hold(key, own, key, 2); };
  EXPECT_EQ(here.settle().kept, (Keys{"host/a.org"}));
  EXPECT_EQ(here.keys.held.at("host/a.org"), (ClaimRecord{own, "host/a.org", {2}}));
}

// The same between the look at the versions and the reading of the entries: these are the later, or the name
// would look given up at the very version that takes it back.
TEST(NamesTenantClaiming, TheEntriesAreReadAfterTheVersionsAreLookedFor) {
  Claiming here;
  here.write(own, acme({"a.org"}));
  here.write(own, acme({}));
  here.keys.hold("host/a.org", own);
  here.keys.hold("name/acme", own);
  here.space.after_seen = [&] { here.write(own, acme({"a.org"})); };
  const auto settled = here.settle();
  EXPECT_EQ(settled.states.at("host/a.org"), ClaimState::confirmed);
  EXPECT_EQ(here.keys.held.at("host/a.org"), (ClaimRecord{own, "host/a.org", {2}})) << "claimed again by the entry that asks now";
}

TEST(NamesTenantClaiming, AHostTakenBackWaitsUntilItIsClaimedAgain) {
  Claiming here;
  here.write(own, acme({"a.org"}));
  here.settle();
  here.write(own, acme({}));
  here.write(own, acme({"a.org"}));
  here.keys.cut_off = true;
  EXPECT_EQ(here.settle().states, (States{{"host/a.org", ClaimState::waiting}, {"name/acme", ClaimState::confirmed}}));
  EXPECT_EQ(here.keys.holders().at("host/a.org"), own) << "and it is served meanwhile";
  here.keys.cut_off = false;
  EXPECT_EQ(here.settle().states.at("host/a.org"), ClaimState::confirmed);
}

// A claim never names a version at which nothing asked for it.
TEST(NamesTenantClaiming, AnEntryWrittenBeforeItsVersionIsToldClaimsNothingYet) {
  Claiming here;
  here.write(own, acme({}));
  here.write(own, acme({"a.org"}));
  here.space.before_version = [&](const std::string& key) {
    if (key.ends_with("/host/a.org")) here.write(own, acme({}));
  };
  const auto settled = here.settle();
  EXPECT_EQ(settled.states, (States{{"host/a.org", ClaimState::waiting}, {"name/acme", ClaimState::confirmed}}));
  EXPECT_TRUE(settled.again);
  EXPECT_FALSE(here.keys.held.contains("host/a.org"));
}

TEST(NamesTenantClaiming, AnEndedTenantGivesUpAllItHad) {
  Claiming here;
  here.write(own, acme({"a.org"}));
  here.settle();
  here.space.entries = end_tenant(own);
  here.keys.unreadable = true;
  EXPECT_TRUE(here.settle().again);
  EXPECT_EQ(here.keys.held.size(), 2U);
  here.keys.unreadable = false;
  const auto settled = here.settle();
  EXPECT_TRUE(settled.states.empty());
  EXPECT_TRUE(settled.kept.empty());
  EXPECT_TRUE(here.keys.held.empty());
  EXPECT_TRUE(here.settle().states.empty()) << "nothing to ask is answered too";
}

TEST(NamesTenantClaiming, TenantsThatCannotBeReadHaveNoStatesAndLoseNothing) {
  Claiming here;
  here.write(own, acme({"a.org"}));
  here.settle();
  here.space.unreadable = true;
  const auto settled = here.settle();
  EXPECT_TRUE(settled.states.empty());
  EXPECT_TRUE(settled.again);
  EXPECT_EQ(here.keys.held.size(), 2U);
}

// The cluster design, 3.7: a renamed thing keeps its old name until the new one is decided its own.
TEST(NamesTenantClaiming, ARenamedTenantKeepsItsOldNameUntilTheNewOneIsItsOwn) {
  Claiming here;
  here.write(own, acme({}));
  here.write(own, acme({}, "bolt"));
  here.keys.hold("name/acme", own);
  here.keys.hold("name/bolt", other);
  const auto lost = here.settle();
  EXPECT_EQ(lost.states, (States{{"name/bolt", ClaimState::taken_by_another}}));
  EXPECT_EQ(lost.kept, (Keys{"name/acme"}));

  // Decided for another after our reading, and then not learnt at all.
  here.keys.held.erase("name/bolt");
  here.keys.before = [&](const std::string& key) {
    if (key == "name/bolt") here.keys.hold(key, other);
  };
  EXPECT_EQ(here.settle().kept, (Keys{"name/acme"}));
  here.keys.before = nullptr;
  here.keys.held.erase("name/bolt");
  here.keys.lose_answers = true;
  EXPECT_EQ(here.settle().kept, (Keys{"name/acme"}));
  EXPECT_EQ(here.keys.holders().at("name/acme"), own);

  here.keys.lose_answers = false;
  here.keys.held.erase("name/bolt");
  here.keys.asked.clear();
  EXPECT_TRUE(here.settle().kept.empty());
  EXPECT_EQ(here.keys.asked, (Keys{"name/bolt", "name/acme"}));
  EXPECT_EQ(here.keys.holders(), (Holders{{"name/bolt", own}}));
}

// The same: except where another asks for the old name, or two that swap names wait on each other for ever.
TEST(NamesTenantClaiming, AnOldNameAnotherTenantAsksForIsLetGoAtOnce) {
  Claiming here;
  here.write(own, acme({}));
  here.write(own, acme({}, "bolt"));
  here.write(other, acme({}));
  here.keys.hold("name/acme", own);
  here.keys.hold("name/bolt", {3});
  const auto settled = here.settle();
  EXPECT_EQ(settled.states, (States{{"name/bolt", ClaimState::taken_by_another}}));
  EXPECT_TRUE(settled.kept.empty());
  EXPECT_FALSE(here.keys.held.contains("name/acme"));
}

TEST(NamesTenantClaiming, TwoTenantsThatSwapNamesEachGetTheOthers) {
  Claiming here;
  here.write(own, acme({"a.org"}));
  here.write(other, acme({"b.org"}, "bolt"));
  here.settle_all();
  here.write(own, acme({"a.org"}, "bolt"));
  here.write(other, acme({"b.org"}));
  EXPECT_TRUE(here.settle().kept.empty());
  // The other tenant's node then finds the name free, and lets its own old name go.
  EXPECT_EQ(here.settle(other).states.at("name/acme"), ClaimState::confirmed);
  EXPECT_EQ(here.settle().states.at("name/bolt"), ClaimState::confirmed);
  EXPECT_EQ(here.keys.holders(), (Holders{{"host/a.org", own}, {"host/b.org", other}, {"name/acme", other}, {"name/bolt", own}}));
}

// What nodes that made a change and stopped had left undone, by a node that made none of them.
TEST(NamesTenantClaiming, OnePassFinishesWhatEveryLostNodeLeft) {
  Claiming here;
  const TenantIdentity ended = {3};
  const TenantIdentity made = {4};
  here.write(own, acme({"a.org"}));
  here.write(other, acme({}, "bolt"));
  here.write(ended, acme({"c.org"}, "cast"));
  here.settle_all();
  here.write(own, acme({"a.org"}, "bolt"));  // two that swap names
  here.write(other, acme({}));
  for (const auto& [key, value] : end_tenant(ended)) here.space.entries.insert_or_assign(key, value);
  here.write(made, acme({"c.org"}, "dawn"));
  const auto settled = here.settle_all();
  EXPECT_FALSE(settled.again);
  EXPECT_TRUE(settled.states.empty());
  EXPECT_EQ(here.keys.holders(), (Holders{{"host/a.org", own}, {"host/c.org", made}, {"name/acme", other}, {"name/bolt", own}, {"name/dawn", made}}));

  here.keys.asked.clear();
  here.settle_all();
  EXPECT_TRUE(here.keys.asked.empty());
}

TEST(NamesTenantClaiming, NoMoreThanItsBoundAreOutAtOnce) {
  Claiming here({.at_once = 3});
  std::vector<std::string> hosts;
  for (char c = 'a'; c <= 'j'; ++c) hosts.push_back(std::string(1, c) + ".org");
  here.write(own, acme(hosts));
  const auto settled = here.settle();
  EXPECT_EQ(here.keys.asked.size(), 11U);
  EXPECT_EQ(here.keys.most_out, 3U);
  EXPECT_EQ(settled.states.size(), 11U);
  for (const auto& [key, state] : settled.states) EXPECT_EQ(state, ClaimState::confirmed) << key;
  EXPECT_THROW(TenantClaiming(here.space, here.keys, {.at_once = 0}), std::invalid_argument);
}

}  // namespace
}  // namespace aonbharr::names
