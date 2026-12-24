//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The namespace note, "Two records for one tenant": what is served of a key that holds more than one
// record, and what names it.

#include <gtest/gtest.h>

#include "aonbharr/names/tenant_entry.h"

namespace aonbharr::names {
namespace {

using dagda::heads::Register;

Tenant serving(const std::string& host) {
  Tenant out;
  out.hosts = {host};
  return out;
}

Register held(const Tenant& tenant, uint64_t stamp) {
  Register out;
  out.value = encode(tenant);
  out.stamp = stamp;
  return out;
}

Register held(const Tenant& greatest, const Tenant& sibling) {
  auto out = held(greatest, 2);
  out.siblings = {held(sibling, 1)};
  return out;
}

TEST(NamesTenantEntry, OneRecordIsServedAsItIs) {
  const auto got = tenant_entry(held(serving("acme.org"), 1));
  EXPECT_EQ(got.tenant, serving("acme.org"));
  EXPECT_EQ(got.records, 1u);
}

TEST(NamesTenantEntry, OfTwoTheStandingOneIsServedAndBothAreCounted) {
  auto retired = serving("acme.org");
  retired.hosts.clear();
  const auto live = tenant_entry(held(serving("new.org"), serving("old.org")));
  EXPECT_EQ(live.tenant, serving("new.org"));
  EXPECT_EQ(live.records, 2u);
  EXPECT_TRUE(is_retired(tenant_entry(held(serving("new.org"), retired)).tenant)) << "the sibling is read too";
}

TEST(NamesTenantEntry, ARecordThatCannotBeReadRefusesTheTenant) {
  auto unreadable = held(serving("new.org"), serving("old.org"));
  unreadable.siblings.front().value = {0xff};
  EXPECT_THROW(tenant_entry(unreadable), BadTenant);
  unreadable = held(serving("new.org"), 1);
  unreadable.value.clear();
  EXPECT_THROW(tenant_entry(unreadable), BadTenant);
}

// A settle or a write on either side changes it; the order the registers are read in does not.
TEST(NamesTenantEntry, TheDigestIsOfEveryRegisterHeld) {
  const auto one = held(serving("new.org"), 2);
  const auto other = held(serving("old.org"), 1);
  auto both = one;
  both.siblings = {other};
  auto turned = other;
  turned.siblings = {one};
  EXPECT_EQ(digest_of(both), digest_of(turned));
  EXPECT_EQ(tenant_entry(both).digest, digest_of(both));
  EXPECT_NE(digest_of(both), digest_of(one));
  EXPECT_NE(digest_of(both), digest_of(other));
  EXPECT_NE(digest_of(held(serving("new.org"), 3)), digest_of(one)) << "the same bytes written again are another record";
}

TEST(NamesTenantEntry, ARetiredTenantIsNeverMadeLiveAgain) {
  const Tenant retired;
  ASSERT_TRUE(is_retired(retired));
  for (const auto& read : {held(retired, 1), held(serving("new.org"), retired), held(retired, serving("new.org"))}) {
    const auto entry = tenant_entry(read);
    EXPECT_TRUE(entry.retired);
    EXPECT_FALSE(why_not_written(entry, serving("back.org")).empty());
    EXPECT_TRUE(why_not_written(entry, retired).empty()) << "it may be settled as retired";
  }
}

TEST(NamesTenantEntry, TwoLiveRecordsAreNotSettledIntoARetiredOne) {
  const auto both = tenant_entry(held(serving("new.org"), serving("old.org")));
  EXPECT_FALSE(both.retired);
  EXPECT_FALSE(why_not_written(both, Tenant{}).empty());
  EXPECT_TRUE(why_not_written(both, serving("new.org")).empty());
  EXPECT_TRUE(why_not_written(tenant_entry(held(serving("new.org"), 1)), Tenant{}).empty()) << "one record is retired by asking";
}

TEST(NamesTenantEntry, EveryRecordHeldIsCountedInItsBytes) {
  const auto both = held(serving("new.org"), serving("old.org"));
  EXPECT_EQ(bytes_held(both), encode(serving("new.org")).size() + encode(serving("old.org")).size());
}

}  // namespace
}  // namespace aonbharr::names
