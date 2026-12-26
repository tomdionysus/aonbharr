//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Which tenant and which keys a request means, before anything is looked up: the rules of the
// design note TODO/2026-12-07-namespace-and-entries.md ("Tenants", "Reads, writes and bounds"), as
// pure code with no port. The host table is built from the loaded tenant records and answers a
// request's Host; the read plan names the keys a GET or HEAD looks up, in order, so the index rule
// and the fallback each cost a lookup only on a miss; scope_covers() is the upload key's prefix rule, the one
// Lugh's may() applies to L1's path scopes.
//
// The Host field is untrusted input: bounded, and any value that is not a host name this table
// can hold selects no tenant.

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/tenant.h"

namespace aonbharr::names {

// A Host field longer than this selects no tenant: a host name and a port.
inline constexpr std::size_t host_field_max_bytes = host_max_bytes + 1 + 1 + 5;

// A host two tenants claim; neither serves it until one record changes.
struct HostConflict {
  std::string host;
  std::vector<std::string> tenants;  // ascending

  bool operator==(const HostConflict&) const = default;
};

class HostTable {
 public:
  // Records keyed by tenant id; each record's hosts are already valid (decode_tenant checks them).
  explicit HostTable(const std::map<std::string, Tenant>& tenants);

  // Each valid host with the one tenant whose decided claim it is (names/tenant_claims.h), so none is in
  // conflict. It takes the place of the constructor above once Dagda decides claims.
  static HostTable of_claims(std::map<std::string, std::string> served);

  // The tenant a Host field (RFC 9110 7.2: uri-host, then an optional port) names: the host
  // compared without case (RFC 9110 4.2.3), one trailing `.` ignored, an exact name before a
  // wildcard, and a wildcard covering exactly one more label (RFC 6125 6.4.3). Nothing for an IP
  // literal, an escape, a host outside the grammar, a bad port, or a host in conflict. Waits on
  // nothing; thread-safe as a const value.
  std::optional<std::string> select(std::string_view field) const;

  // Ascending by host.
  const std::vector<HostConflict>& conflicts() const noexcept { return _conflicts; }

 private:
  HostTable() = default;

  std::map<std::string, std::string> _owner;  // host, exact or `*.`, to tenant id
  std::vector<HostConflict> _conflicts;
};

// What a tenant's record says of a path that holds no entry.
struct ReadRules {
  std::string index;                         // empty: no index rule
  std::string fallback;                      // empty: none
  std::vector<std::string> fallback_except;  // scopes the fallback leaves alone

  bool operator==(const ReadRules&) const = default;
};

ReadRules rules_of(const Tenant& tenant);

// The keys a GET or HEAD of a normal-form path looks up. The first always; on a miss there, the
// second if there is one: a hit there is served when the path ends in `/`, and answered with a
// 301 to `path + "/"` otherwise. No second when the index rule is off (an empty index name) or
// the second key would pass path_max_bytes. On a miss there too, the fallback, served as it is: none
// for a path an exception covers, nor when it is a key the plan has already.
struct ReadPlan {
  std::string first;
  std::optional<std::string> second;
  bool second_redirects = false;
  std::optional<std::string> fallback = std::nullopt;

  bool operator==(const ReadPlan&) const = default;
};

ReadPlan plan_read(const std::string& path, const ReadRules& rules);

// Does an upload key's scope cover a path? Both in normal form. A scope ending in `/` covers every
// path beneath it; any other covers itself and every path beneath it, never a sibling that only
// shares its bytes (`/site` covers `/site/a`, never `/sites`).
bool scope_covers(std::string_view scope, std::string_view path);

}  // namespace aonbharr::names
