//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// A tenant as the entries of one merged space (TODO/2026-12-26-cluster-conformance.md, "Tenants"), so
// that a node cut off from the rest makes and changes tenants at once and nothing of either side is lost
// at the heal. A tenant is known by a random identity, never used again, which begins each of its keys.
//
// What it was made as is one value, its name with a whole record, so no node ever sees part of a new
// tenant. Each later change is a key of its own over that: a setting, a host, a header by name, an upload
// key. The store keeps the later write of each key, so changes to different fields are both kept.
//
// Two things must win over a later write made cut off: a tenant's end and an upload key's withdrawal.
// Each is a mark under a key of its own, written once and never removed, and counts by its key alone. An
// upload key is therefore known by its verifier, not its id: a new secret under an old id is another key.

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/tenant.h"
#include "dannan/net/codec.h"

namespace aonbharr::names {

inline constexpr uint8_t tenant_field_format = 1;

using TenantIdentity = std::array<uint8_t, 16>;

// Lower-case hexadecimal, as keys and the names of path spaces carry it.
std::string identity_text(const TenantIdentity& identity);
// None for anything identity_text() does not give, so one identity has one text.
std::optional<TenantIdentity> identity_named(std::string_view text);

struct NamedTenant {
  std::string name;
  Tenant record;

  bool operator==(const NamedTenant&) const = default;
};

using TenantEntries = std::map<std::string, dannan::net::Bytes>;

struct TenantsHeld {
  std::map<TenantIdentity, NamedTenant> tenants;
  // Changes are here and what they change is not: still arriving, and not to be served.
  std::set<TenantIdentity> arriving;
  // A tenant with an entry that cannot be read is not served, as what the entry changed is not known.
  std::map<TenantIdentity, std::vector<std::string>> unreadable;
  // Upload keys left out because another of the tenant's has the same id, made on the other side of a cut.
  // The one with the lower verifier stands on every node, until a change of either settles it.
  std::map<TenantIdentity, std::vector<std::string>> doubled;  // ids
  std::set<TenantIdentity> ended;
  std::vector<std::string> strays;  // keys that are no tenant's
};

TenantsHeld tenants_of(const TenantEntries& entries);

// What to write, by key. Each throws BadTenant for a name that is no tenant id or a record that cannot
// be encoded.
TenantEntries make_tenant(const TenantIdentity& identity, const NamedTenant& wanted);
// Only the fields that differ from what `entries` hold, so a change says nothing of the others. Throws
// BadTenant too for a tenant that `entries` do not hold whole, and for an upload key once withdrawn.
TenantEntries change_tenant(const TenantIdentity& identity, const TenantEntries& entries, const NamedTenant& wanted);
TenantEntries end_tenant(const TenantIdentity& identity);

}  // namespace aonbharr::names
