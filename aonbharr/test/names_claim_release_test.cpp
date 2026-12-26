//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The cluster design, 3.7 ("an operator's act for a claim whose version no copy has"), and TODO/ACTIVE.md,
// "Claims on names given up": only a claim nothing here accounts for is listed or freed, by a compare with the
// claim as it was read.

#include <gtest/gtest.h>

#include <boost/asio/io_context.hpp>
#include <chrono>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/claim_release.h"
#include "aonbharr/test/fixtures/fake_claim_keys.h"
#include "aonbharr/test/fixtures/fake_tenant_space.h"

namespace aonbharr::names {
namespace {

using Outcome = ClaimReleased::Outcome;
using Claims = std::vector<ClaimsDue::Claim>;

constexpr TenantIdentity own = {1};
constexpr TenantIdentity other = {2};
constexpr TenantIdentity unheard = {3};  // made on a node that was lost with it

struct Releasing {
  Releasing() {
    NamedTenant acme;
    acme.name = "acme";
    acme.record.hosts = {"kept.org"};
    for (const auto& [key, value] : make_tenant(own, acme)) space.entries.insert_or_assign(key, value);
    keys.hold("name/acme", own);
    keys.hold("host/kept.org", own);
    keys.hold("host/lost.org", own, "made", 2);  // by a change this node has not seen
    keys.hold("name/unheard", unheard);
  }

  template <class Answer, class Ask>
  Answer only(Ask ask) {
    std::vector<Answer> answers;
    ask([&](Answer answer) { answers.push_back(std::move(answer)); });
    EXPECT_TRUE(answers.empty()) << "answered inline";
    io.restart();
    io.run();
    EXPECT_EQ(answers.size(), 1U);
    return answers.empty() ? Answer{} : answers.front();
  }
  ClaimsUnseen list() {
    return only<ClaimsUnseen>([&](auto done) { act.list(io.get_executor(), std::move(done)); });
  }
  Outcome release(const std::string& key, const TenantIdentity& holder) {
    return only<ClaimReleased>([&](auto done) { act.release(key, holder, io.get_executor(), std::move(done)); }).outcome;
  }

  boost::asio::io_context io;
  fixtures::FakeTenantSpace space;
  fixtures::FakeClaimKeys keys;
  ClaimRelease act{space, keys, std::chrono::seconds(10)};
};

TEST(NamesClaimRelease, OnlyAClaimNothingHereAccountsForIsListed) {
  Releasing here;
  const auto listed = here.list();
  EXPECT_TRUE(listed.answered);
  EXPECT_EQ(listed.claims, (Claims{{"host/lost.org", own}, {"name/unheard", unheard}}));
  EXPECT_TRUE(here.keys.asked.empty()) << "a list changes nothing";
}

TEST(NamesClaimRelease, AClaimWhoseAskingWasLostIsFreed) {
  Releasing here;
  EXPECT_EQ(here.release("name/unheard", unheard), Outcome::released);
  EXPECT_FALSE(here.keys.held.contains("name/unheard"));
  EXPECT_EQ(here.keys.asked, (std::vector<std::string>{"name/unheard"})) << "and no other is touched";
}

// The act never takes a name from a tenant that asks for it, whichever version its claim names.
TEST(NamesClaimRelease, AClaimItsTenantAsksForStays) {
  Releasing here;
  here.keys.hold("name/acme", own, "made", 2);
  EXPECT_EQ(here.release("name/acme", own), Outcome::not_lost);
  EXPECT_EQ(here.release("host/kept.org", own), Outcome::not_lost);
  EXPECT_TRUE(here.keys.asked.empty());
}

TEST(NamesClaimRelease, AClaimOfAnotherThanTheOneNamedStays) {
  Releasing here;
  EXPECT_EQ(here.release("name/unheard", other), Outcome::not_held);
  EXPECT_EQ(here.release("name/nobody", own), Outcome::not_held);
  EXPECT_TRUE(here.keys.asked.empty());
}

// Between the reading and the compare another node, which has the asking, claims it by a later version.
TEST(NamesClaimRelease, AClaimWrittenAgainMeanwhileStays) {
  Releasing here;
  here.keys.before = [&](const std::string& key) { here.keys.hold(key, unheard, "made", 2); };
  EXPECT_EQ(here.release("name/unheard", unheard), Outcome::not_lost);
  EXPECT_TRUE(here.keys.held.contains("name/unheard"));
}

TEST(NamesClaimRelease, NothingIsFreedOnAReadingThatFailed) {
  for (const int which : {0, 1, 2}) {
    SCOPED_TRACE(which);
    Releasing here;
    here.keys.unreadable = which == 0;
    here.space.unlooked = which == 1;
    here.space.unreadable = which == 2;
    EXPECT_FALSE(here.list().answered);
    EXPECT_EQ(here.release("name/unheard", unheard), Outcome::not_known);
    EXPECT_TRUE(here.keys.asked.empty());
  }
}

TEST(NamesClaimRelease, AnEndThatWasNotLearntIsSaidToBeNotKnown) {
  Releasing here;
  here.keys.lose_answers = true;
  EXPECT_EQ(here.release("name/unheard", unheard), Outcome::not_known);
  here.keys.lose_answers = false;
  EXPECT_EQ(here.release("name/unheard", unheard), Outcome::not_held) << "it was freed, and asking again tells";
}

}  // namespace
}  // namespace aonbharr::names
