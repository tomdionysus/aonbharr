//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The cluster design, 3.7, and TODO/2026-12-26-cluster-conformance.md, "Tenants": a node alone makes and
// changes tenants at once, only the fields that differ are written, and a claim that waits or is lost
// undoes nothing. The stack's web standard, "Changes": a change guarded by what was read (If-Held) is not
// made where this node holds something else. The stack's admin API, "Spread": a write is never said to be
// made without saying how many members hold it, one that wrote nothing included.

#include <gtest/gtest.h>

#include <boost/asio/io_context.hpp>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant_writes.h"
#include "aonbharr/test/fixtures/fake_claim_keys.h"
#include "aonbharr/test/fixtures/fake_tenant_space.h"

namespace aonbharr::names {
namespace {

using Outcome = TenantSaved::Outcome;

NamedTenant acme(std::vector<std::string> hosts, std::string name = "acme") {
  NamedTenant out;
  out.name = std::move(name);
  out.record.hosts = std::move(hosts);
  return out;
}

struct Writing {
  Writing() : claiming(space, keys), writes(space, claiming, io.get_executor()) {}

  auto into(std::vector<TenantSaved>& answers) {
    return [&answers](TenantSaved saved) { answers.push_back(std::move(saved)); };
  }
  void run() {
    io.restart();
    io.run();
  }
  TenantIdentity draw() { return {++drawn}; }
  TenantSaved add(NamedTenant wanted) { return add(draw(), std::move(wanted)); }
  TenantSaved add(const TenantIdentity& identity, NamedTenant wanted) {
    std::vector<TenantSaved> answers;
    writes.add(identity, std::move(wanted), io.get_executor(), into(answers));
    return only(answers);
  }
  TenantSaved change(const TenantIdentity& identity, TenantWrites::Change change) {
    std::vector<TenantSaved> answers;
    writes.change(identity, std::move(change), io.get_executor(), into(answers));
    return only(answers);
  }
  TenantSaved end(const TenantIdentity& identity, TenantWrites::Guard guard = {}) {
    std::vector<TenantSaved> answers;
    writes.end(identity, std::move(guard), io.get_executor(), into(answers));
    return only(answers);
  }
  TenantSaved only(std::vector<TenantSaved>& answers) {
    EXPECT_TRUE(answers.empty()) << "answered inline";
    run();
    EXPECT_EQ(answers.size(), 1U);
    return answers.empty() ? TenantSaved{} : answers.front();
  }

  boost::asio::io_context io;
  uint8_t drawn = 0;
  fixtures::FakeTenantSpace space;
  fixtures::FakeClaimKeys keys;
  TenantClaiming claiming;
  TenantWrites writes;
};

TenantWrites::Change to(NamedTenant wanted) {
  return [wanted = std::move(wanted)](const NamedTenant&) { return std::optional(wanted); };
}

TEST(NamesTenantWrites, ANodeAloneMakesATenantAndSaysWhatWaits) {
  Writing here;
  here.space.held = 1;
  here.space.unseen = {"node-b", "node-c"};
  here.keys.cut_off = true;
  const auto made = here.add(acme({"a.org"}));
  EXPECT_EQ(made.outcome, Outcome::made);
  EXPECT_EQ(made.tenant, acme({"a.org"}));
  EXPECT_EQ(made.held, 1U);
  EXPECT_EQ(made.sought, 3U);
  EXPECT_EQ(made.unseen, (std::vector<std::string>{"node-b", "node-c"}));
  EXPECT_EQ(made.claims.states, (std::map<std::string, ClaimState>{{"host/a.org", ClaimState::waiting}, {"name/acme", ClaimState::waiting}}));
  EXPECT_EQ(tenants_of(here.space.entries).tenants.at(made.identity), acme({"a.org"}));
}

TEST(NamesTenantWrites, ANameInUseHereIsADuplicateAndSaysWhose) {
  Writing here;
  const auto first = here.add(acme({"a.org"}));
  const auto second = here.add(acme({"b.org"}));
  EXPECT_EQ(second.outcome, Outcome::duplicate);
  EXPECT_EQ(second.identity, first.identity);
  EXPECT_EQ(second.tenant, acme({"a.org"}));
  EXPECT_EQ(here.space.writes.size(), 1U);
}

TEST(NamesTenantWrites, AHostAnotherTenantHasIsSaidAndTheRestIsMade) {
  Writing here;
  here.add(acme({"shared.org"}));
  const auto second = here.add(acme({"b.org", "shared.org"}, "bolt"));
  EXPECT_EQ(second.outcome, Outcome::made);
  EXPECT_EQ(second.claims.states.at("host/shared.org"), ClaimState::taken_by_another);
  EXPECT_EQ(second.claims.states.at("host/b.org"), ClaimState::confirmed);
}

TEST(NamesTenantWrites, AChangeWritesOnlyWhatDiffersSoAnothersChangeIsKept) {
  Writing here;
  const auto identity = here.add(acme({"a.org"})).identity;
  auto theirs = acme({"a.org"});
  theirs.record.index = "home.html";
  here.space.before_write = [&] {
    for (const auto& [key, value] : change_tenant(identity, here.space.entries, theirs)) here.space.entries.insert_or_assign(key, value);
  };
  const auto made = here.change(identity, to(acme({"b.org"})));
  EXPECT_EQ(made.outcome, Outcome::made);
  EXPECT_EQ(here.space.writes.back().size(), 2U) << "one host taken away and one added";
  const auto stands = tenants_of(here.space.entries).tenants.at(identity);
  EXPECT_EQ(stands.record.index, "home.html");
  EXPECT_EQ(stands.record.hosts, (std::vector<std::string>{"b.org"}));
  EXPECT_FALSE(here.keys.held.contains("host/a.org"));

  // The same again differs in nothing: no write, and the claims are still said.
  here.space.before_write = nullptr;
  const auto writes = here.space.writes.size();
  const auto again = here.change(identity, [](const NamedTenant& held) { return std::optional(held); });
  EXPECT_EQ(again.outcome, Outcome::made);
  EXPECT_EQ(again.claims.states.at("host/b.org"), ClaimState::confirmed);
  EXPECT_EQ(here.space.writes.size(), writes);
}

TEST(NamesTenantWrites, AChangeToATenantOtherThanTheOneReadIsNotMade) {
  Writing here;
  const auto identity = here.add(acme({"a.org"})).identity;
  EXPECT_EQ(here.change(identity, [](const NamedTenant&) { return std::optional<NamedTenant>(); }).outcome, Outcome::not_held);
  EXPECT_EQ(here.space.writes.size(), 1U);
}

TEST(NamesTenantWrites, AnEndOfATenantOtherThanTheOneReadIsNotMade) {
  Writing here;
  const auto identity = here.add(acme({"a.org"})).identity;
  const auto read = [&](const std::optional<NamedTenant>& held) { return held == acme({"a.org"}); };
  ASSERT_EQ(here.change(identity, to(acme({"b.org"}))).outcome, Outcome::made);
  const auto writes = here.space.writes.size();
  EXPECT_EQ(here.end(identity, read).outcome, Outcome::not_held);
  EXPECT_EQ(here.space.writes.size(), writes);
  ASSERT_EQ(here.change(identity, to(acme({"a.org"}))).outcome, Outcome::made);

  // One that cannot be read whole is not the one read, whatever that was.
  auto& durability = here.space.entries[identity_text(identity) + "/durability"];
  durability = {tenant_field_format + 1};
  EXPECT_EQ(here.end(identity, read).outcome, Outcome::not_held);
  here.space.entries.erase(identity_text(identity) + "/durability");
  EXPECT_EQ(here.end(identity, read).outcome, Outcome::made);
}

TEST(NamesTenantWrites, TwoTenantsSwapNames) {
  Writing here;
  const auto first = here.add(acme({}, "acme")).identity;
  const auto second = here.add(acme({}, "bolt")).identity;
  const auto renamed = here.change(first, to(acme({}, "bolt")));
  EXPECT_EQ(renamed.claims.states.at("name/bolt"), ClaimState::taken_by_another);
  EXPECT_EQ(renamed.claims.kept, (std::vector<std::string>{"name/acme"})) << "nobody asks for it yet";
  EXPECT_EQ(here.change(second, to(acme({}, "acme"))).claims.states.at("name/acme"), ClaimState::taken_by_another);

  // The first tenant's next round lets the name go that is now asked for.
  std::vector<ClaimsSettled> settled;
  here.claiming.settle(first, here.io.get_executor(), [&](ClaimsSettled one) { settled.push_back(std::move(one)); });
  here.run();
  ASSERT_EQ(settled.size(), 1U);
  EXPECT_TRUE(settled[0].kept.empty());
  EXPECT_EQ(here.change(second, to(acme({}, "acme"))).claims.states.at("name/acme"), ClaimState::confirmed);
}

TEST(NamesTenantWrites, AnEndedTenantGivesUpItsClaimsAndIsNoMore) {
  Writing here;
  const auto identity = here.add(acme({"a.org"})).identity;
  const auto ended = here.end(identity);
  EXPECT_EQ(ended.outcome, Outcome::made);
  EXPECT_EQ(ended.tenant, std::nullopt);
  EXPECT_TRUE(here.keys.held.empty());
  EXPECT_EQ(here.end(identity).outcome, Outcome::absent);
  EXPECT_EQ(here.change(identity, to(acme({}))).outcome, Outcome::absent);
  EXPECT_NE(here.add(acme({"a.org"})).identity, identity) << "the name is free, the identity never again";
}

TEST(NamesTenantWrites, ASecondWriteOfOneTenantInHandIsBusyAndAnothersIsNot) {
  Writing here;
  const auto first = here.add(acme({}, "acme")).identity;
  const auto second = here.add(acme({}, "bolt")).identity;
  std::vector<TenantSaved> changes, adds;
  here.writes.change(first, to(acme({"a.org"}, "acme")), here.io.get_executor(), here.into(changes));
  here.writes.change(first, to(acme({"b.org"}, "acme")), here.io.get_executor(), here.into(changes));
  here.writes.change(second, to(acme({"c.org"}, "bolt")), here.io.get_executor(), here.into(adds));
  here.writes.add(here.draw(), acme({}, "new"), here.io.get_executor(), here.into(adds));
  here.writes.add(here.draw(), acme({}, "new"), here.io.get_executor(), here.into(changes));
  here.run();
  ASSERT_EQ(changes.size(), 3U);
  EXPECT_EQ(changes[0].outcome, Outcome::busy);
  EXPECT_EQ(changes[1].outcome, Outcome::busy);
  EXPECT_EQ(changes[2].outcome, Outcome::made);
  EXPECT_EQ(changes[2].tenant, acme({"a.org"}, "acme"));
  ASSERT_EQ(adds.size(), 2U);
  EXPECT_EQ(adds[0].outcome, Outcome::made);
  EXPECT_EQ(adds[1].outcome, Outcome::made);
}

TEST(NamesTenantWrites, AnAddMadeAgainIsTheSameTenantAndOneEndedStaysEnded) {
  Writing here;
  const auto identity = here.draw();
  here.keys.cut_off = true;
  EXPECT_EQ(here.add(identity, acme({"a.org"})).claims.states.at("host/a.org"), ClaimState::waiting);
  ASSERT_EQ(here.change(identity, to(acme({"b.org"}))).outcome, Outcome::made);

  // As after a crash: the later change stands, and the claims are asked for again.
  here.keys.cut_off = false;
  const auto writes = here.space.writes.size();
  const auto again = here.add(identity, acme({"a.org"}));
  EXPECT_EQ(again.outcome, Outcome::made);
  EXPECT_EQ(again.identity, identity);
  EXPECT_EQ(again.tenant, acme({"b.org"}));
  EXPECT_EQ(again.claims.states.at("host/b.org"), ClaimState::confirmed);
  EXPECT_EQ(here.space.writes.size(), writes);
  EXPECT_EQ(tenants_of(here.space.entries).tenants.size(), 1U);

  ASSERT_EQ(here.end(identity).outcome, Outcome::made);
  EXPECT_EQ(here.add(identity, acme({"a.org"})).outcome, Outcome::absent);
  EXPECT_TRUE(tenants_of(here.space.entries).tenants.empty());
}

TEST(NamesTenantWrites, WhatCannotBeReadOrWrittenIsSaidAndTheNextIsTaken) {
  Writing here;
  here.space.unreadable = true;
  EXPECT_EQ(here.add(acme({})).outcome, Outcome::unavailable);
  here.space.unreadable = false;
  here.space.lose_writes = true;
  EXPECT_EQ(here.add(acme({})).outcome, Outcome::unknown);
  EXPECT_TRUE(here.keys.asked.empty()) << "no claim for a write not known to be made";
  here.space.lose_writes = false;
  const auto identity = here.add(acme({})).identity;

  EXPECT_EQ(here.add(acme({}, "Not a name")).outcome, Outcome::refused);
  EXPECT_EQ(here.change(identity, to(acme({"not a host"}))).outcome, Outcome::refused);
  EXPECT_EQ(here.change(identity, to(acme({"a.org"}))).outcome, Outcome::made);

  const TenantIdentity arriving = {77};
  here.space.entries[identity_text(arriving) + "/host/x.org"] = {tenant_field_format, 1};
  EXPECT_EQ(here.change(arriving, to(acme({}))).outcome, Outcome::unavailable);
  here.space.entries[identity_text(identity) + "/durability"] = {tenant_field_format + 1};
  EXPECT_EQ(here.change(identity, to(acme({}))).outcome, Outcome::refused);
  EXPECT_EQ(here.end(identity).outcome, Outcome::made) << "or it would stay for ever";
  EXPECT_EQ(here.end(identity).outcome, Outcome::absent);
}

TEST(NamesTenantWrites, AnAddWhoseEndIsNotLearntIsNeverMadeWithoutSayingHowManyHoldIt) {
  Writing here;
  here.space.held = 1;
  here.space.unseen = {"node-b", "node-c"};
  here.keys.cut_off = true;
  const auto identity = here.draw();
  // The split falls between the check and the write: it lands here, and its end is not learnt.
  here.space.before_write = [&here] { here.space.lands_unknown = true; };
  EXPECT_EQ(here.add(identity, acme({"a.org"})).outcome, Outcome::unknown);
  EXPECT_TRUE(here.keys.asked.empty()) << "no claim for a write not known to be made";
  ASSERT_EQ(tenants_of(here.space.entries).tenants.at(identity), acme({"a.org"})) << "it stands here";
  const auto writes = here.space.writes.size();

  here.space.unheld = true;
  EXPECT_EQ(here.add(identity, acme({"a.org"})).outcome, Outcome::unknown) << "how many hold it is not known";
  EXPECT_TRUE(here.keys.asked.empty());

  here.space.unheld = false;
  const auto short_of = here.add(identity, acme({"a.org"}));
  EXPECT_EQ(short_of.outcome, Outcome::made);
  EXPECT_TRUE(short_of.already);
  EXPECT_EQ(short_of.held, 1U);
  EXPECT_EQ(short_of.sought, 3U);
  EXPECT_EQ(short_of.unseen, (std::vector<std::string>{"node-b", "node-c"}));
  EXPECT_EQ(short_of.claims.states.at("host/a.org"), ClaimState::waiting);

  // The heal.
  here.space.held = 3;
  here.space.unseen = {};
  here.keys.cut_off = false;
  const auto healed = here.add(identity, acme({"a.org"}));
  EXPECT_EQ(healed.outcome, Outcome::made);
  EXPECT_TRUE(healed.already);
  EXPECT_EQ(healed.held, 3U);
  EXPECT_EQ(healed.sought, 3U);
  EXPECT_EQ(healed.claims.states.at("host/a.org"), ClaimState::confirmed);
  EXPECT_EQ(here.space.writes.size(), writes) << "no repeat writes";
  EXPECT_EQ(tenants_of(here.space.entries).tenants.size(), 1U);
}

TEST(NamesTenantWrites, AChangeThatAltersNothingSaysHowManyHoldIt) {
  Writing here;
  const auto identity = here.add(acme({"a.org"})).identity;
  const auto writes = here.space.writes.size();
  const auto asked = here.keys.asked.size();
  here.space.held = 1;
  here.space.unseen = {"node-c", "node-d"};
  here.space.unheld = true;
  EXPECT_EQ(here.change(identity, to(acme({"a.org"}))).outcome, Outcome::unknown);
  EXPECT_EQ(here.keys.asked.size(), asked) << "no claim for a write not known to be held";

  here.space.unheld = false;
  const auto same = here.change(identity, to(acme({"a.org"})));
  EXPECT_EQ(same.outcome, Outcome::made);
  EXPECT_TRUE(same.already);
  EXPECT_EQ(same.held, 1U);
  EXPECT_EQ(same.sought, 3U);
  EXPECT_EQ(same.unseen, (std::vector<std::string>{"node-c", "node-d"}));
  EXPECT_EQ(here.space.writes.size(), writes);
  ASSERT_FALSE(here.space.holders_asked.empty());
  for (const auto& key : here.space.holders_asked.back()) EXPECT_EQ(key.rfind(identity_text(identity) + "/", 0), 0U) << key;
}

TEST(NamesTenantWrites, ARepeatLeavesAnotherNodesLaterChangeAlone) {
  Writing here;
  const auto identity = here.draw();
  ASSERT_EQ(here.add(identity, acme({"a.org"})).outcome, Outcome::made);
  // Another node's later change arrives by the merge.
  for (const auto& [key, value] : change_tenant(identity, here.space.entries, acme({"b.org"}))) here.space.entries.insert_or_assign(key, value);
  const auto arrived = here.space.entries;
  const auto writes = here.space.writes.size();
  const auto again = here.add(identity, acme({"a.org"}));
  EXPECT_EQ(again.outcome, Outcome::made);
  EXPECT_EQ(again.tenant, acme({"b.org"}));
  EXPECT_EQ(again.held, 3U);
  EXPECT_EQ(here.space.writes.size(), writes) << "nothing stamped again";
  EXPECT_EQ(here.space.entries, arrived);
}

}  // namespace
}  // namespace aonbharr::names
