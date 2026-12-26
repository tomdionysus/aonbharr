//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// TODO/2026-12-26-cluster-conformance.md, "Tenants": a change writes only what it changes, two sides of a
// split are both kept, a withdrawn upload key and an ended tenant never come back, and a tenant that is
// not here whole, or cannot be read, is not served.

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "aonbharr/names/tenant_fields.h"

namespace aonbharr::names {
namespace {

constexpr TenantIdentity identity = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff};
const std::string own = "00112233445566778899aabbccddeeff/";

UploadKey key_of(std::string id, uint8_t secret) {
  UploadKey out;
  out.id = std::move(id);
  out.verifier.fill(secret);
  out.scope = "/";
  return out;
}

NamedTenant acme() {
  NamedTenant out;
  out.name = "acme";
  out.record.hosts = {"example.org"};
  out.record.entries_max = 1000;
  out.record.headers = {{"x-frame-options", "DENY"}};
  out.record.upload_keys = {key_of("deploy", 1)};
  return out;
}

// What the store holds once both have reached it: `later` wins the keys they share.
TenantEntries over(TenantEntries earlier, const TenantEntries& later) {
  for (const auto& [key, value] : later) earlier.insert_or_assign(key, value);
  return earlier;
}

std::vector<std::string> keys_of(const TenantEntries& entries) {
  std::vector<std::string> out;
  for (const auto& [key, value] : entries) out.push_back(key);
  return out;
}

NamedTenant only(const TenantEntries& entries) {
  const auto held = tenants_of(entries);
  EXPECT_EQ(held.tenants.size(), 1U);
  EXPECT_TRUE(held.unreadable.empty());
  return held.tenants.contains(identity) ? held.tenants.at(identity) : NamedTenant{};
}

TEST(NamesTenantFields, ANewTenantIsOneValueAndReadsBackAsItWas) {
  const auto made = make_tenant(identity, acme());
  EXPECT_EQ(keys_of(made), (std::vector<std::string>{own + "made"}));
  EXPECT_EQ(only(made), acme());
}

TEST(NamesTenantFields, AChangeWritesOnlyTheFieldsThatDiffer) {
  const auto made = make_tenant(identity, acme());
  EXPECT_TRUE(change_tenant(identity, made, acme()).empty());
  auto wanted = acme();
  wanted.name = "acme-2";
  wanted.record.hosts = {"example.net"};
  wanted.record.durability = Durability::durable;
  wanted.record.entries_max = 5;
  wanted.record.upload_max = 6;
  wanted.record.cache.no_store = true;
  wanted.record.index = "home.html";
  wanted.record.fallback = "/app.html";
  wanted.record.fallback_except = {"/api"};
  wanted.record.headers = {{"referrer-policy", "no-referrer"}};
  const auto change = change_tenant(identity, made, wanted);
  EXPECT_EQ(keys_of(change), (std::vector<std::string>{own + "cache", own + "durability", own + "entries_max", own + "fallback", own + "header/referrer-policy",
                                                       own + "header/x-frame-options", own + "host/example.net", own + "host/example.org", own + "index",
                                                       own + "name", own + "upload_max"}));
  EXPECT_EQ(only(over(made, change)), wanted);
}

TEST(NamesTenantFields, ChangesToDifferentFieldsOnTwoSidesAreBothKept) {
  const auto made = make_tenant(identity, acme());
  auto here = acme();
  here.record.entries_max = 5;
  here.record.headers.insert(here.record.headers.begin(), {"referrer-policy", "no-referrer"});
  auto there = acme();
  there.record.hosts = {"example.net", "example.org"};
  there.record.headers = {{"x-frame-options", "SAMEORIGIN"}};
  const auto first = change_tenant(identity, made, here);
  const auto second = change_tenant(identity, made, there);

  auto both = acme();
  both.record.entries_max = 5;
  both.record.hosts = {"example.net", "example.org"};
  both.record.headers = {{"referrer-policy", "no-referrer"}, {"x-frame-options", "SAMEORIGIN"}};
  EXPECT_EQ(only(over(over(made, first), second)), both);
  EXPECT_EQ(only(over(over(made, second), first)), both);
}

TEST(NamesTenantFields, AWithdrawnUploadKeyStaysOutWhateverIsWrittenLater) {
  const auto made = make_tenant(identity, acme());
  auto without = acme();
  without.record.upload_keys.clear();
  const auto withdrawal = change_tenant(identity, made, without);
  auto narrowed = acme();
  narrowed.record.upload_keys[0].scope = "/docs";
  const auto change = change_tenant(identity, made, narrowed);
  const auto entries = over(over(made, withdrawal), change);
  EXPECT_TRUE(only(entries).record.upload_keys.empty());

  EXPECT_THROW((void)change_tenant(identity, entries, acme()), BadTenant);
  auto renewed = acme();
  renewed.record.upload_keys = {key_of("deploy", 2)};
  EXPECT_EQ(only(over(entries, change_tenant(identity, entries, renewed))), renewed);
}

TEST(NamesTenantFields, OneOfTwoUploadKeysWithOneIdStandsUntilThatIdIsChanged) {
  const auto made = make_tenant(identity, acme());
  auto here = acme();
  here.record.upload_keys = {key_of("deploy", 1), key_of("press", 7)};
  auto there = acme();
  there.record.upload_keys = {key_of("deploy", 1), key_of("press", 5)};
  const auto entries = over(over(made, change_tenant(identity, made, here)), change_tenant(identity, made, there));
  EXPECT_EQ(only(entries), there);
  EXPECT_EQ(tenants_of(entries).doubled.at(identity), (std::vector<std::string>{"press"}));

  auto other = there;
  other.record.entries_max = 5;
  EXPECT_EQ(keys_of(change_tenant(identity, entries, other)), (std::vector<std::string>{own + "entries_max"}));
  const auto after = over(entries, change_tenant(identity, entries, acme()));
  EXPECT_EQ(only(after), acme());
  EXPECT_TRUE(tenants_of(after).doubled.empty());
}

TEST(NamesTenantFields, AnEndedTenantStaysEndedWhateverIsWrittenLater) {
  const auto made = make_tenant(identity, acme());
  auto changed = acme();
  changed.record.entries_max = 5;
  const auto held = tenants_of(over(over(made, end_tenant(identity)), change_tenant(identity, made, changed)));
  EXPECT_TRUE(held.tenants.empty());
  EXPECT_TRUE(held.ended.contains(identity));
}

TEST(NamesTenantFields, ChangesThatComeBeforeTheTenantAreStillArriving) {
  const auto made = make_tenant(identity, acme());
  auto wanted = acme();
  wanted.record.entries_max = 5;
  const auto change = change_tenant(identity, made, wanted);
  const auto held = tenants_of(change);
  EXPECT_TRUE(held.tenants.empty());
  EXPECT_TRUE(held.arriving.contains(identity));
  EXPECT_THROW((void)change_tenant(identity, change, wanted), BadTenant);
}

TEST(NamesTenantFields, ATenantWithAnEntryThatCannotBeReadIsNamedAndNotServed) {
  const auto made = make_tenant(identity, acme());
  for (const std::string field : {"entries_max", "colour", "host/not a host", "header/set-cookie", "key/1234", "withdrawn/1234", "durability", "name"}) {
    SCOPED_TRACE(field);
    const auto entries = over(made, {{own + field, {tenant_field_format, 9}}});
    const auto held = tenants_of(entries);
    EXPECT_TRUE(held.tenants.empty());
    ASSERT_TRUE(held.unreadable.contains(identity));
    EXPECT_EQ(held.unreadable.at(identity), (std::vector<std::string>{own + field}));
    EXPECT_THROW((void)change_tenant(identity, entries, acme()), BadTenant);
  }
  EXPECT_EQ(tenants_of({{"stray", {}}, {"00FF/made", {}}}).strays, (std::vector<std::string>{"00FF/made", "stray"}));
}

TEST(NamesTenantFields, ANameOrARecordThatCannotBeKeptIsRefused) {
  auto unnamed = acme();
  unnamed.name = "Not_An_Id";
  auto unhosted = acme();
  unhosted.record.hosts = {"not a host"};
  const auto made = make_tenant(identity, acme());
  for (const auto& wanted : {unnamed, unhosted}) {
    EXPECT_THROW((void)make_tenant(identity, wanted), BadTenant);
    EXPECT_THROW((void)change_tenant(identity, made, wanted), BadTenant);
  }
}

TEST(NamesTenantFields, AnIdentityIsReadFromItsOneTextAlone) {
  const TenantIdentity identity = {0x0a, 0xff, 3};
  const auto text = identity_text(identity);
  EXPECT_EQ(text, "0aff0300000000000000000000000000");
  EXPECT_EQ(identity_named(text), identity);
  for (const std::string other : {"", "acme", "0AFF0300000000000000000000000000", "0aff030000000000000000000000000", "0aff03000000000000000000000000000",
                                  "0aff030000000000000000000000000g"})
    EXPECT_EQ(identity_named(other), std::nullopt) << other;
}

}  // namespace
}  // namespace aonbharr::names
