//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The question a tenant's change puts to every member, and the answer (names/tenant_holding.h): one
// encoding each, refused when it is anything else, and a roster's digest that tells two rosters apart.

#include <gtest/gtest.h>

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

TenantHolding holding() {
  TenantHolding out;
  out.roster = roster_digest({node(1), node(2)});
  out.current = true;
  out.held = HeldTenant{{7, node(2)}, dannan::identity::sha256({})};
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
  answers.peers[node(3)].held->version.stamp++;
  expect_named(answers, "another record");

  answers = agreed;
  answers.peers[node(3)].held->digest = {};  // the version is the same
  expect_named(answers, "another record");

  answers = agreed;
  answers.peers[node(3)].held.reset();
  expect_named(answers, "another record");
}

TEST(NamesTenantHolding, ANodeThatIsBehindSaysSoOfItself) {
  TenantAnswers answers{holding(), {{node(2), holding()}}, {}};
  answers.own.current = false;
  answers.own.held.reset();
  EXPECT_EQ(disagreement(answers), "this node is behind its peers");
}

}  // namespace
}  // namespace aonbharr::names
