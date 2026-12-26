//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The cluster design, 3.7, on a claim whose name is no longer asked for: any node gives it up when its copy
// has seen the entry that asked and what came after, the tenant asks for the name nowhere, and the new name
// is its own, or it has ended, or another asks for the old one. What is not here is no evidence.

#include <gtest/gtest.h>

#include <iterator>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/claim_record.h"

namespace aonbharr::names {
namespace {

using Claims = std::vector<ClaimsDue::Claim>;

constexpr TenantIdentity own = {1};
constexpr TenantIdentity other = {2};

NamedTenant named(std::string name, std::vector<std::string> hosts = {}) {
  NamedTenant out;
  out.name = std::move(name);
  out.record.hosts = std::move(hosts);
  return out;
}

void put(TenantEntries& entries, const TenantEntries& more) {
  for (const auto& [key, value] : more) entries.insert_or_assign(key, value);
}

ClaimRead claim(const TenantIdentity& identity, std::string field, EntrySeen seen = EntrySeen::stands) { return {{identity, std::move(field), {7}}, seen}; }

// A tenant made as acme with a.org, and then changed.
TenantEntries changed_to(const NamedTenant& wanted) {
  auto entries = make_tenant(own, named("acme", {"a.org"}));
  put(entries, change_tenant(own, entries, wanted));
  return entries;
}

TEST(NamesClaimRecord, AClaimIsReadAsItWasWrittenAndAnythingElseIsRefused) {
  const ClaimRecord held{own, "host/a.org", {1, 2, 3}};
  const auto bytes = encode_claim(held);
  EXPECT_EQ(decode_claim(bytes), held);

  for (std::size_t size = 0; size < bytes.size(); ++size) EXPECT_THROW(decode_claim(std::span(bytes).first(size)), BadTenant) << size;
  auto longer = bytes;
  longer.push_back(0);
  EXPECT_THROW(decode_claim(longer), BadTenant);
  auto later = bytes;
  later[0] = claim_record_format + 1;
  EXPECT_THROW(decode_claim(later), BadTenant);

  EXPECT_NO_THROW(encode_claim({own, "made", dannan::net::Bytes(1024, 1)}));
  EXPECT_THROW(encode_claim({own, "made", dannan::net::Bytes(1025, 1)}), BadTenant);
  EXPECT_THROW(encode_claim({own, "made", {}}), BadTenant) << "a version that names nothing";
  EXPECT_THROW(encode_claim({own, "", {1}}), BadTenant);
}

TEST(NamesClaimRecord, WhatNobodyHasIsTakenAndWhatIsHadIsLeft) {
  const auto entries = make_tenant(own, named("acme", {"a.org"}));
  EXPECT_EQ(claims_due(entries, {}).take, (Claims{{"host/a.org", own}, {"name/acme", own}}));
  const auto had = claims_due(entries, {{"host/a.org", claim(own, "made")}, {"name/acme", claim(other, "made", EntrySeen::cannot_say)}});
  EXPECT_TRUE(had.take.empty());
  EXPECT_TRUE(had.rewrite.empty());
  EXPECT_TRUE(had.give_up.empty());
}

TEST(NamesClaimRecord, AnyNodeFinishesARenameOnceTheNewNameIsHad) {
  const auto entries = changed_to(named("bolt", {"a.org"}));
  std::map<std::string, ClaimRead> decided{{"name/acme", claim(own, "made")}};
  EXPECT_TRUE(claims_due(entries, decided).give_up.empty()) << "the new name is not decided";
  decided["name/bolt"] = claim(other, "made", EntrySeen::cannot_say);
  EXPECT_TRUE(claims_due(entries, decided).give_up.empty()) << "the rename lost, and it has its old name";
  decided["name/bolt"] = claim(own, "name", EntrySeen::moved_on);
  EXPECT_TRUE(claims_due(entries, decided).give_up.empty()) << "a node with an older copy may still free the new name";
  decided["name/bolt"] = claim(own, "name");
  EXPECT_EQ(claims_due(entries, decided).give_up, (Claims{{"name/acme", own}}));
}

TEST(NamesClaimRecord, ACopyThatHasNotSeenTheAskingFreesNothing) {
  const auto entries = changed_to(named("bolt"));
  for (const auto seen : {EntrySeen::cannot_say, EntrySeen::not_seen}) {
    const auto due =
        claims_due(entries, {{"host/a.org", claim(own, "host/a.org", seen)}, {"name/acme", claim(own, "name", seen)}, {"name/bolt", claim(own, "name")}});
    EXPECT_TRUE(due.give_up.empty());
    EXPECT_TRUE(due.rewrite.empty());
  }
}

TEST(NamesClaimRecord, ADroppedHostIsGivenUpWithNothingInItsPlace) {
  const auto entries = changed_to(named("acme"));
  for (const auto seen : {EntrySeen::stands, EntrySeen::moved_on})
    EXPECT_EQ(claims_due(entries, {{"host/a.org", claim(own, "made", seen)}}).give_up, (Claims{{"host/a.org", own}}));
}

TEST(NamesClaimRecord, AnOldNameAnotherAsksForIsLetGoAtOnce) {
  auto entries = changed_to(named("bolt", {"a.org"}));
  put(entries, make_tenant(other, named("acme")));
  EXPECT_EQ(claims_due(entries, {{"name/acme", claim(own, "made")}}).give_up, (Claims{{"name/acme", own}}));
}

TEST(NamesClaimRecord, ANameTakenBackIsClaimedAgainByTheEntryThatAsksNow) {
  auto entries = changed_to(named("bolt"));
  put(entries, change_tenant(own, entries, named("acme", {"a.org"})));
  const auto due = claims_due(entries, {{"host/a.org", claim(own, "made")}, {"name/acme", claim(own, "made")}});
  EXPECT_EQ(due.rewrite, (Claims{{"host/a.org", own}, {"name/acme", own}}));
  EXPECT_TRUE(due.give_up.empty());
  EXPECT_EQ(asking_field(own, entries, "name/acme"), "name");
  EXPECT_EQ(asking_field(own, entries, "host/a.org"), "host/a.org");

  EXPECT_EQ(claims_due(entries, {{"name/acme", claim(own, "name", EntrySeen::moved_on)}}).rewrite, (Claims{{"name/acme", own}}));
  EXPECT_TRUE(claims_due(entries, {{"name/acme", claim(own, "name")}}).rewrite.empty());
}

TEST(NamesClaimRecord, WhatAnEndedTenantStillHasIsFoundAndNothingElse) {
  auto entries = make_tenant(other, named("bolt", {"b.org"}));
  put(entries, end_tenant(own));
  const auto due = claims_due(entries, {{"host/a.org", claim(own, "made")},
                                        {"host/b.org", claim(other, "made")},
                                        {"name/acme", claim(own, "made")},
                                        {"name/before", claim(other, "name", EntrySeen::cannot_say)},
                                        {"name/bolt", claim(other, "made")}});
  EXPECT_EQ(due.give_up, (Claims{{"host/a.org", own}, {"name/acme", own}}));
}

TEST(NamesClaimRecord, AnEndedTenantHasNoneAndOneNotKnownHereKeepsItsOwn) {
  const std::map<std::string, ClaimRead> decided{{"name/acme", claim(own, "made", EntrySeen::cannot_say)}};
  EXPECT_EQ(claims_due(end_tenant(own), decided).give_up, (Claims{{"name/acme", own}}));
  EXPECT_TRUE(claims_due({}, decided).give_up.empty());

  auto arriving = changed_to(named("bolt"));
  arriving.erase(identity_text(own) + "/made");
  EXPECT_TRUE(claims_due(arriving, {{"name/acme", claim(own, "made")}}).give_up.empty());
  auto unreadable = changed_to(named("bolt"));
  unreadable[identity_text(own) + "/later"] = {9};
  EXPECT_TRUE(claims_due(unreadable, {{"host/a.org", claim(own, "made")}}).give_up.empty());
}

}  // namespace
}  // namespace aonbharr::names
