//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A stored tenant record, through the decoder. Only BadTenant may escape it, and a record has one
// encoding: whatever it accepts encodes back to exactly the bytes it read.

#include <algorithm>
#include <span>
#include <stdexcept>
#include <vector>

#include "aonbharr/names/tenant.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::names;

void check(std::span<const uint8_t> data) {
  Tenant tenant;
  try {
    tenant = decode_tenant(data);
  } catch (const BadTenant&) {
    return;
  }
  const dannan::net::Bytes again = encode(tenant);
  if (!std::equal(again.begin(), again.end(), data.begin(), data.end())) throw std::logic_error("tenant: a second encoding");
}

std::vector<dannan::net::Bytes> seeds() {
  Tenant least;
  least.durability = Durability::replicated;
  least.index = "";

  Tenant full;
  full.hosts = {"*.example.org", "example.org", "xn--caf-dma.example"};
  full.entries_max = 1000000;
  full.upload_max = 1ull << 26;
  full.cache.max_age = 3600;
  full.fallback = "/index.html";
  full.fallback_except = {"/.well-known/", "/assets/"};
  full.headers = {{"content-security-policy", "default-src 'self'"}, {"x-content-type-options", "nosniff"}, {"x-robots-tag", "noindex"}};
  full.upload_keys = {UploadKey{"deploy", {}, "/site/"}, UploadKey{"z", {}, "/caf%C3%A9/"}};
  return {encode(least), encode(full)};
}

const dannan::fuzz::Registration registration("tenant", check, seeds);

}  // namespace
