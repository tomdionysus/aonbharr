//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A file left for the tenants, through the decoder. Only BadTenant may escape it, and an order has one
// encoding.

#include <algorithm>
#include <span>
#include <stdexcept>
#include <vector>

#include "aonbharr/names/tenant_order.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::names;

void check(std::span<const uint8_t> data) {
  TenantOrder order;
  try {
    order = decode_tenant_order(data);
  } catch (const BadTenant&) {
    return;
  }
  const dannan::net::Bytes again = encode(order);
  if (!std::equal(again.begin(), again.end(), data.begin(), data.end())) throw std::logic_error("tenant order: a second encoding");
}

std::vector<dannan::net::Bytes> seeds() {
  Tenant record;
  record.hosts = {"acme.org"};
  record.headers = {{"referrer-policy", "no-referrer"}};
  TenantEdit edit;
  edit.change.left = 1765411200;
  edit.change.fallback = "/index.html";
  edit.change.headers = {{"referrer-policy", ""}, {"x-frame-options", "DENY"}};
  TenantEdit begun = edit;
  begun.begun = TenantEdit::Begun{{7}, held_fields(edit.change, record)};
  return {encode(TenantOrder(TenantAdd{{1, 2, 3}, record})), encode(TenantOrder(edit)), encode(TenantOrder(begun))};
}

const dannan::fuzz::Registration registration("tenant_order", check, seeds);

}  // namespace
