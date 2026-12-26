//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What `aonbharrd set-tenant` asks of a tenant's record (the namespace note, "A single-page app"):
// the fields named and nothing else, so that a new content policy is one argument and the rest need
// not be known. The command cannot read the store, so it leaves a change in the node's state and the
// daemon applies it to the record it finds (names/tenant_intake.h). The values are absolute: a change
// applied twice is the change applied once.
//
// Before it writes the record the daemon puts into the change the version of the one it read, its
// base. A change found with a base may have been made already: it is made again only to that version.
//
// As with the record, decode_tenant_change() is a parser of untrusted input with one encoding for
// each change, and encode() refuses what it would. A field that no record could carry is refused in
// the change; what only the record can tell (its size with its hosts and keys, an exception to a
// fallback it does not have) is refused when the result is encoded.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/entry.h"
#include "aonbharr/names/tenant.h"
#include "dagda/heads/register_map.h"
#include "dannan/net/codec.h"

namespace aonbharr::names {

inline constexpr uint8_t tenant_change_format = 3;
inline constexpr std::size_t tenant_change_max_bytes = dagda::heads::RegisterMap::value_max_bytes;
// The end of a change's file name, after the tenant's id; no tenant id has a `.`.
inline constexpr std::string_view tenant_change_suffix = ".change";

struct TenantChange {
  int64_t left = 0;                                         // when, in seconds since the epoch
  std::optional<std::string> fallback;                      // empty: none, nor its exceptions
  std::optional<std::vector<std::string>> fallback_except;  // in place of those there
  std::optional<CachePolicy> cache;
  std::optional<std::vector<std::string>> hosts;  // in place of those there
  std::optional<Durability> durability;
  std::optional<uint64_t> entries_max;
  std::optional<uint64_t> upload_max;
  std::optional<std::string> index;   // empty: no index rule
  std::vector<TenantHeader> headers;  // ascending, no repeats; an empty value takes the header away

  std::optional<dagda::heads::RegisterVersion> base;  // the record it is being made to; the daemon's, never the command's

  bool operator==(const TenantChange&) const = default;
};

// Throws BadTenant for a change of nothing, or one format 3 cannot carry.
dannan::net::Bytes encode(const TenantChange& change);
// Throws BadTenant for anything but exactly one format 3 change of at most tenant_change_max_bytes.
TenantChange decode_tenant_change(std::span<const uint8_t> bytes);

// The tenant with the change made; encode() judges whether a record can carry it.
Tenant applied(const TenantChange& change, Tenant tenant);

// The change that makes `held` hold the settings of `wanted`, given whole: every setting named, the
// headers `held` has and `wanted` does not taken away, the keys left alone. No base: the caller's.
TenantChange whole_settings(const Tenant& wanted, const Tenant& held);

// What `tenant` holds in the fields the change names, as a change: made to that tenant it changes nothing.
// A fallback taken away takes its exceptions, so they are said too.
TenantChange held_fields(const TenantChange& change, const Tenant& tenant);

// The fields the change names, for a log: never their values.
std::string changed_fields(const TenantChange& change);

// Those of them that `tenant` does not hold as the change asks; empty when the change is made.
std::string unmet_fields(const TenantChange& change, const Tenant& tenant);

// The tenant whose change a file of this name is, empty for any other name.
std::string_view changed_tenant(std::string_view file_name);

}  // namespace aonbharr::names
