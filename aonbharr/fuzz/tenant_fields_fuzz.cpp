//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The entries of the tenants' space, as another node may have written them: each input is entries, a key
// and a value by length. Reading them throws nothing, no tenant is both served and refused, and one that is
// served can be asked for as it stands with nothing to write.

#include <span>
#include <stdexcept>
#include <vector>

#include "aonbharr/names/tenant_fields.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::names;

dannan::net::Bytes joined(const TenantEntries& entries) {
  dannan::net::Writer out;
  for (const auto& [key, value] : entries) {
    out.string(key);
    out.bytes(value);
  }
  return out.take();
}

void check(std::span<const uint8_t> data) {
  TenantEntries entries;
  try {
    dannan::net::Reader in(data);
    while (in.remaining() > 0) {
      auto key = in.string();
      entries.insert_or_assign(std::move(key), in.bytes());
    }
  } catch (const dannan::net::DecodeError&) {
    // What was read before it stands.
  }
  const auto held = tenants_of(entries);
  for (const auto& [identity, tenant] : held.tenants) {
    if (held.unreadable.contains(identity) || held.arriving.contains(identity) || held.ended.contains(identity))
      throw std::logic_error("tenant_fields: served and refused");
    if (!change_tenant(identity, entries, tenant).empty()) throw std::logic_error("tenant_fields: no change that writes something");
  }
}

std::vector<dannan::net::Bytes> seeds() {
  const TenantIdentity identity = {1, 2, 3};
  NamedTenant tenant;
  tenant.name = "acme";
  tenant.record.hosts = {"example.org"};
  tenant.record.headers = {{"x-frame-options", "DENY"}};
  tenant.record.upload_keys = {{"deploy", {}, "/"}};
  const auto made = make_tenant(identity, tenant);
  auto wanted = tenant;
  wanted.name = "other";
  wanted.record.hosts = {"example.net"};
  wanted.record.fallback = "/app.html";
  wanted.record.headers.clear();
  wanted.record.upload_keys[0].verifier.fill(1);
  auto changed = made;
  changed.merge(change_tenant(identity, made, wanted));
  auto ended = made;
  ended.merge(end_tenant(identity));
  return {joined(made), joined(changed), joined(ended)};
}

const dannan::fuzz::Registration registration("tenant_fields", check, seeds);

}  // namespace
