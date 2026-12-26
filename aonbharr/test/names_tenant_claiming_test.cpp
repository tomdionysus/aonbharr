//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The cluster design, 3.7 (R20), and TODO/2026-12-26-cluster-conformance.md, "Tenants": a name is accepted
// now and confirmed when it is decided, the first decided first; each claim is decided by itself, and only
// the change that drops a claim gives it up.

#include <gtest/gtest.h>

#include <boost/asio/io_context.hpp>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "aonbharr/names/tenant_claiming.h"
#include "aonbharr/test/fixtures/fake_claim_keys.h"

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

using States = std::map<std::string, ClaimState>;

struct Claiming {
  explicit Claiming(TenantClaimingOptions options = {}) : claiming(keys, options) {}

  ClaimsSettled settle(const std::optional<NamedTenant>& wanted, const std::vector<std::string>& dropped = {}, const std::set<std::string>& asked_for = {}) {
    std::vector<ClaimsSettled> answers;
    claiming.settle(own, wanted, dropped, asked_for, io.get_executor(), [&](ClaimsSettled settled) { answers.push_back(std::move(settled)); });
    EXPECT_TRUE(answers.empty()) << "answered inline";
    io.restart();
    io.run();
    EXPECT_EQ(answers.size(), 1U);
    return answers.empty() ? ClaimsSettled{} : answers.front();
  }

  boost::asio::io_context io;
  fixtures::FakeClaimKeys keys;
  TenantClaiming claiming;
};

TEST(NamesTenantClaiming, ANewTenantHasItsNameAndHostsOnceTheyAreDecided) {
  Claiming here;
  const auto settled = here.settle(acme({"example.org", "www.example.org"}));
  EXPECT_EQ(settled.states,
            (States{{"host/example.org", ClaimState::confirmed}, {"host/www.example.org", ClaimState::confirmed}, {"name/acme", ClaimState::confirmed}}));
  EXPECT_EQ(here.keys.held.at("host/example.org"), own);
  EXPECT_TRUE(settled.why.empty());

  here.keys.asked.clear();
  EXPECT_EQ(here.settle(acme({"example.org", "www.example.org"})).states, settled.states);
  EXPECT_TRUE(here.keys.asked.empty()) << "what it has is not asked for again";
}

TEST(NamesTenantClaiming, TheFirstDecidedHasAHostAndTheOtherTenantKeepsTheRest) {
  Claiming here;
  here.keys.before = [&](const std::string& key) {
    if (key == "host/shared.org") here.keys.held.emplace(key, other);  // decided after our reading
  };
  const auto settled = here.settle(acme({"example.org", "shared.org"}));
  EXPECT_EQ(settled.states,
            (States{{"host/example.org", ClaimState::confirmed}, {"host/shared.org", ClaimState::taken_by_another}, {"name/acme", ClaimState::confirmed}}));
  EXPECT_EQ(here.keys.held.at("host/shared.org"), other);
}

TEST(NamesTenantClaiming, CutOffEachClaimWaitsAndIsConfirmedAfterTheHeal) {
  Claiming here;
  here.keys.cut_off = true;
  for (const bool unreadable : {false, true}) {
    here.keys.unreadable = unreadable;
    const auto waiting = here.settle(acme({"example.org"}));
    EXPECT_EQ(waiting.states, (States{{"host/example.org", ClaimState::waiting}, {"name/acme", ClaimState::waiting}}));
    EXPECT_FALSE(waiting.why.empty());
  }

  here.keys.cut_off = here.keys.unreadable = false;
  EXPECT_EQ(here.settle(acme({"example.org"})).states, (States{{"host/example.org", ClaimState::confirmed}, {"name/acme", ClaimState::confirmed}}));
}

TEST(NamesTenantClaiming, AnAnswerThatWasLostIsWaitingAndAskingAgainTells) {
  Claiming here;
  here.keys.held.emplace("host/dropped.org", own);
  here.keys.lose_answers = true;
  const auto lost = here.settle(acme({}), {"host/dropped.org"});
  EXPECT_EQ(lost.states, (States{{"name/acme", ClaimState::waiting}}));
  EXPECT_EQ(lost.kept, (std::vector<std::string>{"host/dropped.org"}));

  here.keys.lose_answers = false;
  const auto again = here.settle(acme({}), lost.kept);
  EXPECT_EQ(again.states, (States{{"name/acme", ClaimState::confirmed}}));
  EXPECT_TRUE(again.kept.empty());
}

TEST(NamesTenantClaiming, AClaimIsGivenUpOnlyByTheChangeThatDropsIt) {
  Claiming here;
  here.keys.held = {{"host/a.org", own}, {"host/b.org", own}, {"host/c.org", other}, {"host/d.org", own}, {"name/acme", own}};
  // d.org is not in this node's fields and its change dropped nothing of it: another node may just have added it.
  const auto settled = here.settle(acme({"b.org"}), {"host/a.org", "host/b.org", "host/c.org", "host/a.org"});
  EXPECT_TRUE(settled.kept.empty());
  EXPECT_EQ(here.keys.held, (std::map<std::string, TenantIdentity>{{"host/b.org", own}, {"host/c.org", other}, {"host/d.org", own}, {"name/acme", own}}));
  EXPECT_EQ(here.keys.asked, (std::vector<std::string>{"host/a.org"}));
}

TEST(NamesTenantClaiming, AnEndedTenantGivesUpAllItHad) {
  Claiming here;
  here.keys.held = {{"host/a.org", own}, {"name/acme", own}};
  here.keys.unreadable = true;  // a reading that failed is no reason to keep one
  const auto settled = here.settle(std::nullopt, {"name/acme", "host/a.org"});
  EXPECT_TRUE(settled.states.empty());
  EXPECT_TRUE(settled.kept.empty());
  EXPECT_TRUE(here.keys.held.empty());
  EXPECT_TRUE(here.settle(std::nullopt).states.empty()) << "nothing to ask is answered too";
}

// The cluster design, 3.7: a renamed thing keeps its old name until the new one is decided its own.
TEST(NamesTenantClaiming, ARenamedTenantKeepsItsOldNameUntilTheNewOneIsItsOwn) {
  Claiming here;
  here.keys.held = {{"name/acme", own}, {"name/bolt", other}};
  const auto lost = here.settle(acme({}, "bolt"), {"name/acme"});
  EXPECT_EQ(lost.states, (States{{"name/bolt", ClaimState::taken_by_another}}));
  EXPECT_EQ(lost.kept, (std::vector<std::string>{"name/acme"}));
  EXPECT_EQ(here.keys.held.at("name/acme"), own);

  // Decided for another after our reading, and then not learnt at all.
  here.keys.held.erase("name/bolt");
  here.keys.before = [&](const std::string& key) {
    if (key == "name/bolt") here.keys.held.emplace(key, other);
  };
  EXPECT_EQ(here.settle(acme({}, "bolt"), {"name/acme"}).kept, (std::vector<std::string>{"name/acme"}));
  here.keys.before = nullptr;
  here.keys.held.erase("name/bolt");
  here.keys.lose_answers = true;
  EXPECT_EQ(here.settle(acme({}, "bolt"), {"name/acme"}).kept, (std::vector<std::string>{"name/acme"}));
  EXPECT_EQ(here.keys.held.at("name/acme"), own);

  here.keys.lose_answers = false;
  here.keys.held.erase("name/bolt");
  here.keys.asked.clear();
  const auto won = here.settle(acme({}, "bolt"), {"name/acme"});
  EXPECT_TRUE(won.kept.empty());
  EXPECT_EQ(here.keys.asked, (std::vector<std::string>{"name/bolt", "name/acme"}));
  EXPECT_EQ(here.keys.held, (std::map<std::string, TenantIdentity>{{"name/bolt", own}}));
}

// The same: except where another asks for the old name, or two that swap names wait on each other for ever.
TEST(NamesTenantClaiming, AnOldNameAnotherTenantAsksForIsLetGoAtOnce) {
  Claiming here;
  here.keys.held = {{"name/acme", own}, {"name/bolt", other}};
  const auto settled = here.settle(acme({}, "bolt"), {"name/acme"}, {"name/acme"});
  EXPECT_EQ(settled.states, (States{{"name/bolt", ClaimState::taken_by_another}}));
  EXPECT_TRUE(settled.kept.empty());
  EXPECT_FALSE(here.keys.held.contains("name/acme"));

  // It is no leave to give up what this tenant wants, or what no change of its dropped.
  here.keys.held = {{"name/bolt", own}, {"host/a.org", own}};
  EXPECT_TRUE(here.settle(acme({}, "bolt"), {}, {"name/bolt", "host/a.org"}).kept.empty());
  EXPECT_EQ(here.keys.held.size(), 2U);
}

TEST(NamesTenantClaiming, TwoTenantsThatSwapNamesEachGetTheOthers) {
  Claiming here;
  here.keys.held = {{"name/acme", own}, {"name/bolt", other}};
  const std::map<TenantIdentity, NamedTenant> tenants{{own, acme({"a.org"}, "bolt")}, {other, acme({"b.org"}, "acme")}};
  const auto asked_for = claims_others_want(own, tenants);
  EXPECT_EQ(asked_for, (std::set<std::string>{"host/b.org", "name/acme"}));
  EXPECT_TRUE(here.settle(tenants.at(own), {"name/acme"}, asked_for).kept.empty());

  // The other tenant's node then finds the name free, and lets its own old name go.
  std::vector<ClaimsSettled> theirs;
  here.claiming.settle(other, tenants.at(other), {"name/bolt"}, claims_others_want(other, tenants), here.io.get_executor(),
                       [&](ClaimsSettled settled) { theirs.push_back(std::move(settled)); });
  here.io.restart();
  here.io.run();
  ASSERT_EQ(theirs.size(), 1U);
  EXPECT_EQ(theirs[0].states.at("name/acme"), ClaimState::confirmed);

  EXPECT_EQ(here.settle(tenants.at(own)).states.at("name/bolt"), ClaimState::confirmed);
  EXPECT_EQ(here.keys.held, (std::map<std::string, TenantIdentity>{{"host/a.org", own}, {"host/b.org", other}, {"name/acme", other}, {"name/bolt", own}}));
}

TEST(NamesTenantClaiming, NoMoreThanItsBoundAreOutAtOnce) {
  Claiming here({.at_once = 3});
  std::vector<std::string> hosts;
  for (char c = 'a'; c <= 'j'; ++c) hosts.push_back(std::string(1, c) + ".org");
  const auto settled = here.settle(acme(hosts));
  EXPECT_EQ(here.keys.asked.size(), 11U);
  EXPECT_EQ(here.keys.most_out, 3U);
  for (const auto& [key, state] : settled.states) EXPECT_EQ(state, ClaimState::confirmed) << key;
  EXPECT_THROW(TenantClaiming(here.keys, {.at_once = 0}), std::invalid_argument);
}

}  // namespace
}  // namespace aonbharr::names
