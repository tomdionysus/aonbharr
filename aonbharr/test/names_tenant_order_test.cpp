//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// TODO/ACTIVE.md, "The operator's files over merged tenants": what a file must carry to be made again
// safely, and that anything else is refused as BadTenant.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include "aonbharr/names/tenant_order.h"

namespace aonbharr::names {
namespace {

TenantEdit edit() {
  TenantEdit out;
  out.change.left = 1765411200;
  out.change.fallback = "";
  out.change.headers = {{"referrer-policy", ""}, {"x-frame-options", "DENY"}};
  return out;
}

Tenant record() {
  Tenant out;
  out.hosts = {"acme.org"};
  out.fallback = "/index.html";
  out.fallback_except = {"/api/"};
  out.headers = {{"referrer-policy", "no-referrer"}};
  return out;
}

TEST(NamesTenantOrder, EachKindIsReadAsItWasWritten) {
  auto begun = edit();
  begun.begun = TenantEdit::Begun{{7}, held_fields(begun.change, record())};
  for (const TenantOrder& order : {TenantOrder(TenantAdd{{1, 2}, record()}), TenantOrder(edit()), TenantOrder(begun)})
    EXPECT_EQ(decode_tenant_order(encode(order)), order);
}

TEST(NamesTenantOrder, WhatItsFieldsHeldPutsATenantBack) {
  const auto before = held_fields(edit().change, record());
  EXPECT_EQ(before.fallback_except, record().fallback_except) << "taken away with the fallback";
  EXPECT_EQ(applied(before, record()), record());
  EXPECT_EQ(applied(before, applied(edit().change, record())), record());
}

TEST(NamesTenantOrder, WhatIsNotAnOrderIsRefused) {
  const auto good = encode(TenantOrder(edit()));
  for (std::size_t size = 0; size < good.size(); ++size) EXPECT_THROW(decode_tenant_order(std::span(good).first(size)), BadTenant) << "cut to " << size;
  auto longer = good;
  longer.push_back(0);
  EXPECT_THROW(decode_tenant_order(longer), BadTenant);
  auto later = good;
  later[0] = tenant_order_format + 1;
  EXPECT_THROW(decode_tenant_order(later), BadTenant);
  auto other = good;
  other[1] = 9;
  EXPECT_THROW(decode_tenant_order(other), BadTenant);
  EXPECT_THROW(decode_tenant_order(dannan::net::Bytes(tenant_order_max_bytes + 1)), BadTenant);
}

TEST(NamesTenantOrder, AChangeWithABaseIsRefused) {
  auto based = edit();
  based.change.base.emplace().stamp = 4;
  EXPECT_THROW(encode(TenantOrder(based)), BadTenant);
}

}  // namespace
}  // namespace aonbharr::names
