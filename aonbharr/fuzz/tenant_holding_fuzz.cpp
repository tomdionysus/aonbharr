//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The question about a tenant's record and its answer, each through its decoder. Only BadTenant may
// escape, and each value has one encoding.

#include <algorithm>
#include <span>
#include <stdexcept>
#include <vector>

#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_holding.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::names;

template <class Again>
void one_encoding(std::span<const uint8_t> data, Again again) {
  dannan::net::Bytes bytes;
  try {
    bytes = again(data);
  } catch (const BadTenant&) {
    return;
  }
  if (!std::equal(bytes.begin(), bytes.end(), data.begin(), data.end())) throw std::logic_error("tenant holding: a second encoding");
}

void check(std::span<const uint8_t> data) {
  one_encoding(data, [](std::span<const uint8_t> bytes) { return encode_tenant_question(decode_tenant_question(bytes)); });
  one_encoding(data, [](std::span<const uint8_t> bytes) { return encode(decode_tenant_holding(bytes)); });
}

std::vector<dannan::net::Bytes> seeds() {
  TenantHolding behind;
  TenantHolding lagging;
  lagging.lags.insert(dannan::identity::NodeId{});
  TenantHolding none;
  none.current = true;
  TenantHolding held;
  held.current = true;
  held.held = HeldTenant{};
  return {encode_tenant_question("acme"), encode(behind), encode(lagging), encode(none), encode(held)};
}

const dannan::fuzz::Registration registration("tenant_holding", check, seeds);

}  // namespace
