//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The question a tenant's change puts to every member, and the answer (names/tenant_holding.h): one
// encoding each, refused when it is anything else, and a roster's digest that tells two rosters apart.
// Each answer names the members its node has stood down, so that members that do not agree on it are
// named with what to do (Tom, 2026-12-22).
// A member that has not caught up names the peers it lags and those it did not hear from, in Dagda's
// meanings (dagda::CaughtUp): behind is a holder alive and ahead, unheard one that did not answer.

#include <gtest/gtest.h>

#include <algorithm>
#include <set>
#include <string>

#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_holding.h"

namespace aonbharr::names {
namespace {

using dannan::identity::NodeId;

NodeId node(uint8_t last) {
  NodeId id;
  id.bytes[15] = last;
  return id;
}

dannan::identity::Hash256 token(uint8_t of) { return dannan::identity::sha256(dannan::net::Bytes{of}); }

TenantHolding holding() {
  TenantHolding out;
  out.roster = roster_digest({node(1), node(2)});
  out.current = true;
  out.held = entry_digest({token(1)});
  return out;
}

TEST(NamesTenantHolding, AQuestionReadsBackAsAsked) {
  EXPECT_EQ(decode_tenant_question(encode_tenant_question("acme")), "acme");
  EXPECT_THROW((void)encode_tenant_question("Not An Id"), BadTenant);
}

TEST(NamesTenantHolding, AnAnswerReadsBackAsGiven) {
  auto given = holding();
  EXPECT_EQ(decode_tenant_holding(encode(given)), given);
  given.held.reset();
  EXPECT_EQ(decode_tenant_holding(encode(given)), given);
  given.current = false;
  EXPECT_EQ(decode_tenant_holding(encode(given)), given);
}

TenantHolding lagging() {
  TenantHolding out;
  out.roster = roster_digest({node(1), node(2), node(3)});
  out.lags = {node(2), node(3)};
  out.unheard = {node(1)};
  return out;
}

TEST(NamesTenantHolding, AnAnswerNamesTheMembersStoodDown) {
  auto given = holding();
  given.departed = {node(3), node(4)};
  EXPECT_EQ(decode_tenant_holding(encode(given)), given);
  given.current = false;
  given.held.reset();
  given.lags = {node(2)};
  EXPECT_EQ(decode_tenant_holding(encode(given)), given);
}

// The stood-down set is last: a count and the ids, ascending, each once.
TEST(NamesTenantHolding, AMemberStoodDownTwiceOrOutOfOrderIsRefused) {
  auto given = holding();
  given.departed = {node(3), node(4)};
  auto swapped = encode(given);
  const auto end = swapped.end();
  std::swap_ranges(end - 32, end - 16, end - 16);
  EXPECT_THROW((void)decode_tenant_holding(swapped), BadTenant);
  auto twice = encode(given);
  std::copy(twice.end() - 32, twice.end() - 16, twice.end() - 16);
  EXPECT_THROW((void)decode_tenant_holding(twice), BadTenant);
}

TEST(NamesTenantHolding, AMemberBehindSaysWhomItLagsAndWhomItDidNotHear) {
  const auto given = lagging();
  EXPECT_EQ(decode_tenant_holding(encode(given)), given);
  auto only = given;
  only.lags.clear();
  EXPECT_EQ(decode_tenant_holding(encode(only)), only);
}

// Only a member that has not caught up lags anyone.
TEST(NamesTenantHolding, AMemberThatIsCurrentLagsNobody) {
  auto given = holding();
  given.lags = {node(2)};
  EXPECT_THROW((void)encode(given), BadTenant);
  given = holding();
  given.unheard = {node(2)};
  EXPECT_THROW((void)encode(given), BadTenant);
}

// Each peer once, in order: one encoding for each answer.
TEST(NamesTenantHolding, APeerNamedTwiceOrOutOfOrderIsRefused) {
  TenantHolding one;
  one.lags = {node(2)};
  const auto whole = encode(one);  // format, roster, state, then a count and an id
  // The id twice: everything to its end, then the id and the rest again.
  dannan::net::Bytes twice(whole.begin(), whole.begin() + 38 + 16);
  twice.insert(twice.end(), whole.begin() + 38, whole.end());
  twice[34 + 3] = 2;  // the count of lags, big-endian, says two
  EXPECT_THROW((void)decode_tenant_holding(twice), BadTenant);
  TenantHolding two;
  two.lags = {node(2), node(3)};
  auto swapped = encode(two);
  std::swap_ranges(swapped.begin() + 38, swapped.begin() + 54, swapped.begin() + 54);
  EXPECT_THROW((void)decode_tenant_holding(swapped), BadTenant);
}

// What Dagda says of a node's catching up, as a member's answer: each peer once, however many of its
// heads this node lacks.
TEST(NamesTenantHolding, WhatDagdaSaysOfCatchingUpIsAnAnswer) {
  dagda::CaughtUp with;
  with.finished = true;
  with.behind = {{node(2), {1, {}}}, {node(2), {2, {}}}, {node(3), {2, {}}}};
  with.unheard = {node(1)};
  const auto roster = roster_digest({node(1), node(2), node(3)});
  EXPECT_EQ(behind(roster, with), lagging());
}

TEST(NamesTenantHolding, AMemberThatIsBehindNamesNoRecord) {
  auto given = holding();
  given.current = false;
  EXPECT_THROW((void)encode(given), BadTenant);
}

TEST(NamesTenantHolding, AnythingElseIsRefused) {
  for (const auto& whole : {encode_tenant_question("acme"), encode(holding())}) {
    const bool question = whole.size() < 32;
    const auto read = [question](const dannan::net::Bytes& bytes) { question ? (void)decode_tenant_question(bytes) : (void)decode_tenant_holding(bytes); };
    for (std::size_t size = 0; size < whole.size(); ++size) {
      EXPECT_THROW(read(dannan::net::Bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size))), BadTenant) << size;
    }
    auto longer = whole;
    longer.push_back(0);
    EXPECT_THROW(read(longer), BadTenant);
    auto later = whole;
    later[0] = tenant_holding_format + 1;
    EXPECT_THROW(read(later), BadTenant);
  }
  auto odd = encode(holding());
  odd[33] = 3;  // the state, after the format and the roster's digest
  EXPECT_THROW((void)decode_tenant_holding(odd), BadTenant);
}

// The namespace note, "Two records for one tenant": members agree only when they hold the same
// registers, however each lists them.
TEST(NamesTenantHolding, AnEntrysDigestIsAllItsRegisters) {
  const auto both = entry_digest({token(1), token(2)});
  EXPECT_EQ(both, entry_digest({token(2), token(1)}));
  EXPECT_NE(both, entry_digest({token(1)}));
  EXPECT_NE(both, entry_digest({token(2)}));
  EXPECT_NE(both, entry_digest({token(1), token(3)}));
}

TEST(NamesTenantHolding, ARostersDigestIsItsMembers) {
  const auto both = roster_digest({node(1), node(2)});
  EXPECT_EQ(both, roster_digest({node(2), node(1)}));
  EXPECT_NE(both, roster_digest({node(1)}));
  EXPECT_NE(both, roster_digest({node(1), node(3)}));
  EXPECT_NE(both, roster_digest({node(1), node(2), node(3)}));
}

std::string name(uint8_t last) { return dannan::identity::to_string(node(last)); }

TEST(NamesTenantHolding, MembersThatHoldTheSameRecordAgree) {
  TenantAnswers answers{holding(), {{node(2), holding()}}, {}};
  EXPECT_EQ(disagreement(answers), "");
  answers.own.held.reset();
  answers.peers[node(2)].held.reset();
  EXPECT_EQ(disagreement(answers), "") << "and where none holds one";
}

// Each names the member it lies with and no other.
TEST(NamesTenantHolding, AMemberThatDoesNotAgreeIsNamed) {
  const TenantAnswers agreed{holding(), {{node(2), holding()}, {node(3), holding()}}, {}};
  const auto expect_named = [](const TenantAnswers& answers, const std::string& what) {
    const auto why = disagreement(answers);
    EXPECT_NE(why.find(what), std::string::npos) << why;
    EXPECT_NE(why.find(name(3)), std::string::npos) << why;
    EXPECT_EQ(why.find(name(2)), std::string::npos) << why;
  };
  auto answers = agreed;
  answers.peers.erase(node(3));
  answers.silent[node(3)] = "no route";
  expect_named(answers, "did not answer (no route)");

  answers = agreed;
  answers.peers[node(3)].roster = roster_digest({node(1), node(3)});
  expect_named(answers, "agreed roster");

  answers = agreed;
  answers.peers[node(3)].current = false;
  answers.peers[node(3)].held.reset();
  expect_named(answers, "behind");

  answers = agreed;
  answers.peers[node(3)].held = entry_digest({token(2)});
  expect_named(answers, "another record");

  answers = agreed;
  answers.peers[node(3)].held = entry_digest({token(1), token(2)});  // the same record, and another beside it
  expect_named(answers, "another record");

  answers = agreed;
  answers.peers[node(3)].held.reset();
  expect_named(answers, "another record");
}

// A member stood down on some members and not on others: each asks a different set, so nothing is
// made until every live member has stood it down, or it is back. The ones that have not are named.
TEST(NamesTenantHolding, MembersThatDoNotAgreeOnWhoIsStoodDownAreNamed) {
  TenantAnswers answers{holding(), {{node(2), holding()}, {node(4), holding()}}, {}};
  answers.own.departed = {node(3)};
  answers.peers[node(4)].departed = {node(3)};
  EXPECT_EQ(disagreement(answers), name(3) + " is stood down on this node and " + name(4) + ", and not on " + name(2) +
                                       ": stand it down there too (aonbharrd stand-down), or bring it back");

  answers.own.departed.clear();
  answers.peers[node(4)].departed.clear();
  answers.peers[node(2)].departed = {node(3)};
  answers.silent[node(3)] = "no route";  // asked here, since it is not stood down here
  EXPECT_EQ(disagreement(answers), name(3) + " is stood down on " + name(2) + ", and not on this node and " + name(4) +
                                       ": stand it down there too (aonbharrd stand-down), or bring it back");

  answers.silent.clear();
  answers.peers[node(2)].departed.clear();
  answers.own.departed = answers.peers[node(2)].departed = answers.peers[node(4)].departed = {node(3)};
  EXPECT_EQ(disagreement(answers), "") << "all have stood it down";
}

TEST(NamesTenantHolding, ANodeThatIsBehindSaysSoOfItself) {
  TenantAnswers answers{holding(), {{node(2), holding()}}, {}};
  answers.own.current = false;
  answers.own.held.reset();
  EXPECT_EQ(disagreement(answers), "this node is behind its peers");
}

// Lagging a peer is a member that repair brings level; not hearing one says nothing of the data.
TEST(NamesTenantHolding, ANodeBehindNamesThePeersItLagsOrDidNotHear) {
  TenantAnswers answers{holding(), {{node(2), holding()}, {node(3), holding()}}, {}};
  answers.own.current = false;
  answers.own.held.reset();
  answers.own.lags = {node(2)};
  answers.own.unheard = {node(3)};
  EXPECT_EQ(disagreement(answers), "this node lags its peers: " + name(2));
  answers.own.lags.clear();
  EXPECT_EQ(disagreement(answers), "this node is not known to be caught up, as it did not hear from " + name(3));
}

TEST(NamesTenantHolding, APeerBehindIsNamedWithThoseItLags) {
  TenantAnswers answers{holding(), {{node(2), holding()}, {node(3), holding()}}, {}};
  answers.peers[node(3)] = lagging();
  answers.peers[node(3)].roster = answers.own.roster;
  answers.peers[node(3)].lags = {node(1)};
  answers.peers[node(3)].unheard = {node(2)};
  EXPECT_EQ(disagreement(answers), "behind its peers: " + name(3) + ", which lags " + name(1));
  answers.peers[node(3)].lags.clear();
  EXPECT_EQ(disagreement(answers), "behind its peers: " + name(3) + ", which did not hear from " + name(2));
}

}  // namespace
}  // namespace aonbharr::names
