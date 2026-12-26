//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What a decided claim on a name or a host says, and what any node may do about the claims it reads (the
// cluster design, 3.7; TODO/ACTIVE.md, "Claims on names given up"). A claim says who holds it and which
// entry of the tenant's asked for it, by that entry's version. So a node that finds the name no longer asked
// for can tell whether it has seen the asking and what came after, or has not heard of it yet: a crash of the
// node that made a change leaves no name held for ever, and a node with an old copy frees nothing still wanted.
//
// Pure: the reading, and the compare on the one key with the value read, are the caller's.

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant_claims.h"
#include "aonbharr/names/tenant_fields.h"

namespace aonbharr::names {

inline constexpr uint8_t claim_record_format = 1;

struct ClaimRecord {
  TenantIdentity identity{};
  std::string field;           // the entry that asked, by its key without the identity
  dannan::net::Bytes version;  // that entry's, as the store named it; never read here

  bool operator==(const ClaimRecord&) const = default;
};

// Each throws BadTenant for what is no claim.
dannan::net::Bytes encode_claim(const ClaimRecord& claim);
ClaimRecord decode_claim(std::span<const uint8_t> bytes);

// What this node's copy says of the entry a claim names, at that version.
enum class EntrySeen : uint8_t {
  cannot_say,  // proves nothing
  not_seen,    // it may yet arrive
  stands,      // it is what the entry holds now
  moved_on,    // seen, and written since
};

struct ClaimRead {
  ClaimRecord claim;
  EntrySeen seen = EntrySeen::cannot_say;
};

struct ClaimsDue {
  using Claim = std::pair<std::string, TenantIdentity>;  // by key, and the tenant it is asked or held for
  std::vector<Claim> take;                               // wanted, and decided for nobody
  std::vector<Claim> rewrite;                            // the tenant's own and wanted, by an entry other than the claim names
  std::vector<Claim> give_up;
};

// The entry that asks for `key` now, for a ClaimRecord: the change that last touched it, else what the tenant
// was made as. `key` is one the tenant of `identity` wants by `entries`.
std::string asking_field(const TenantIdentity& identity, const TenantEntries& entries, const std::string& key);

// `decided` holds every claim read that has a holder. A tenant that is not here, is arriving or has an entry
// that cannot be read is no evidence, so nothing is due for it.
ClaimsDue claims_due(const TenantEntries& entries, const std::map<std::string, ClaimRead>& decided);
// The claims nothing here accounts for: the entry that asked was not seen, and the holder neither wants the name
// by `entries` nor has ended. Their askings are still to arrive, or were lost.
std::vector<ClaimsDue::Claim> claims_unseen(const TenantEntries& entries, const std::map<std::string, ClaimRead>& decided);

}  // namespace aonbharr::names
