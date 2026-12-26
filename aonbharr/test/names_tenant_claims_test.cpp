//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// TODO/2026-12-26-cluster-conformance.md, "Tenants": the first decided holds a name or a host, a tenant
// that lost one is told so and keeps the rest, and only its own claims are ever given up.

#include <gtest/gtest.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "aonbharr/names/route.h"
#include "aonbharr/names/tenant_claims.h"

namespace aonbharr::names {
namespace {

constexpr TenantIdentity own = {1};
constexpr TenantIdentity other = {2};

NamedTenant acme(std::vector<std::string> hosts) {
  NamedTenant out;
  out.name = "acme";
  out.record.hosts = std::move(hosts);
  return out;
}

TEST(NamesTenantClaims, ANewTenantAsksForItsNameAndEachHost) {
  const auto standing = claims_of(own, acme({"*.example.org", "example.org"}), {});
  EXPECT_EQ(standing.to_take, (std::vector<std::string>{"host/*.example.org", "host/example.org", "name/acme"}));
  for (const auto& [key, state] : standing.states) EXPECT_EQ(claim_state_name(state), "waiting") << key;
  EXPECT_EQ(standing.states.size(), 3U);
}

TEST(NamesTenantClaims, AClaimAnotherTenantHasIsNotAskedForUntilItIsFree) {
  const auto wanted = acme({"example.org", "shared.org"});
  std::map<std::string, TenantIdentity> decided = {{"host/example.org", own}, {"host/shared.org", other}, {"name/acme", own}};
  const auto lost = claims_of(own, wanted, decided);
  EXPECT_EQ(claim_state_name(lost.states.at("host/example.org")), "confirmed");
  EXPECT_EQ(claim_state_name(lost.states.at("host/shared.org")), "taken by another");
  EXPECT_TRUE(lost.to_take.empty());

  decided.erase("host/shared.org");
  EXPECT_EQ(claims_of(own, wanted, decided).to_take, (std::vector<std::string>{"host/shared.org"}));
}

TEST(NamesTenantClaims, OnlyItsOwnClaimsAreUnwanted) {
  const std::map<std::string, TenantIdentity> decided = {{"host/dropped.org", own}, {"host/elsewhere.org", other}, {"name/acme", own}, {"name/before", own}};
  EXPECT_EQ(claims_of(own, acme({}), decided).unwanted, (std::vector<std::string>{"host/dropped.org", "name/before"}));
  const auto ended = claims_of(own, std::nullopt, decided);
  EXPECT_EQ(ended.unwanted, (std::vector<std::string>{"host/dropped.org", "name/acme", "name/before"}));
  EXPECT_TRUE(ended.states.empty());
}

TEST(NamesTenantClaims, WhatAnEndedTenantStillHasIsFoundAndNothingElse) {
  const TenantIdentity standing = {3};
  const std::map<std::string, TenantIdentity> decided = {{"host/a.org", own}, {"host/b.org", standing}, {"name/acme", own}, {"name/before", standing}};
  EXPECT_EQ(claims_of_the_ended({own, other}, decided), (std::map<TenantIdentity, std::vector<std::string>>{{own, {"host/a.org", "name/acme"}}}));
}

// The cluster design, 3.7: a host goes to the first decided claim (R20), and an exact name wins at once over
// an older wildcard (R21).
TEST(NamesTenantClaims, AHostIsServedByTheTenantWhoseClaimIsDecided) {
  const TenantIdentity first = {7};
  const TenantIdentity second = {8};
  const auto wants = [](std::string name, std::vector<std::string> hosts) {
    NamedTenant out;
    out.name = std::move(name);
    out.record.hosts = std::move(hosts);
    return out;
  };
  const std::map<TenantIdentity, NamedTenant> tenants{{first, wants("one", {"*.example.org", "shared.org"})},
                                                      {second, wants("two", {"shared.org", "waiting.example.org", "www.example.org"})}};
  // "dropped.org" is still the first tenant's claim, which no longer wants it.
  const std::map<std::string, TenantIdentity> decided{
      {"host/*.example.org", first}, {"host/dropped.org", first}, {"host/shared.org", second}, {"host/www.example.org", second}};

  const auto table = HostTable::of_claims(hosts_served(tenants, decided));
  EXPECT_EQ(table.select("shared.org"), identity_text(second));
  EXPECT_EQ(table.select("WWW.example.org:443"), identity_text(second));
  EXPECT_EQ(table.select("waiting.example.org"), identity_text(first)) << "until its own claim is decided, the wildcard's";
  EXPECT_EQ(table.select("dropped.org"), std::nullopt);
  EXPECT_TRUE(table.conflicts().empty());
}

}  // namespace
}  // namespace aonbharr::names
