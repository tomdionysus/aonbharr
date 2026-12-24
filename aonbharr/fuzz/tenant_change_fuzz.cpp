//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A change left for a tenant, through the decoder. Only BadTenant may escape it; a change has one
// encoding; and applying it twice is applying it once, whatever it says.

#include <algorithm>
#include <span>
#include <stdexcept>
#include <vector>

#include "aonbharr/names/tenant_change.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::names;

void check(std::span<const uint8_t> data) {
  TenantChange change;
  try {
    change = decode_tenant_change(data);
  } catch (const BadTenant&) {
    return;
  }
  const dannan::net::Bytes again = encode(change);
  if (!std::equal(again.begin(), again.end(), data.begin(), data.end())) throw std::logic_error("tenant change: a second encoding");
  Tenant tenant;
  tenant.fallback = "/index.html";
  tenant.headers = {{"referrer-policy", "no-referrer"}, {"x-robots-tag", "noindex"}};
  const Tenant once = applied(change, tenant);
  if (applied(change, once) != once) throw std::logic_error("tenant change: a second application changed more");
  if (!unmet_fields(change, once).empty()) throw std::logic_error("tenant change: made, and not met");
  if (unmet_fields(change, tenant).empty() != (once == tenant)) throw std::logic_error("tenant change: a difference not named");
}

std::vector<dannan::net::Bytes> seeds() {
  TenantChange clears;
  clears.left = 1765411200;
  clears.fallback = "";
  clears.cache = CachePolicy{};
  clears.headers = {{"referrer-policy", ""}, {"x-robots-tag", ""}};

  TenantChange sets;
  sets.fallback = "/index.html";
  sets.fallback_except = {"/.well-known/", "/assets/"};
  sets.cache = CachePolicy{.no_cache = true};
  sets.headers = {{"content-security-policy", "default-src 'self'"}, {"link", "</a.css>; rel=preload"}, {"x-content-type-options", "nosniff"}};
  TenantChange begun = sets;
  begun.base.emplace().bytes.front() = 0x01;
  // The admin API's PUT: every setting named.
  Tenant wanted;
  wanted.hosts = {"*.acme.org", "acme.org"};
  wanted.durability = Durability::replicated;
  wanted.entries_max = 1000;
  wanted.upload_max = 1 << 20;
  wanted.index = "";
  wanted.headers = {{"x-frame-options", "DENY"}};
  Tenant held;
  held.headers = {{"referrer-policy", "no-referrer"}};
  TenantChange whole = whole_settings(wanted, held);
  whole.base = begun.base;
  return {encode(clears), encode(sets), encode(begun), encode(whole)};
}

const dannan::fuzz::Registration registration("tenant_change", check, seeds);

}  // namespace
