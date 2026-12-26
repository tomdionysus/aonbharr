//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The names tenants hold, each a decided key of its own whose value says which tenant (names/claim_record.h)
// (TODO/2026-12-26-cluster-conformance.md, "Tenants"): its name, and each host it serves. A tenant's
// fields say what it wants (names/tenant_fields.h) and its claims say what it has. The first decided
// holds a claim, until it is given up.
//
// Pure: where each claim stands, worked out from what was read.

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/tenant_fields.h"

namespace aonbharr::names {

std::string name_key(std::string_view name);
std::string host_key(std::string_view host);  // exact, or a wildcard as the record writes it

enum class ClaimState : uint8_t {
  confirmed,         // decided for this tenant
  waiting,           // decided for nobody, or it could not be learnt
  taken_by_another,  // decided for another tenant
};

// As the admin API says it.
std::string_view claim_state_name(ClaimState state);

struct ClaimsStanding {
  std::map<std::string, ClaimState> states;  // by key, each the tenant wants
  std::vector<std::string> to_take;          // wanted, and decided for nobody
  // Its own and no longer wanted. Whether it may be given up is claims_due()'s to say.
  std::vector<std::string> unwanted;
};

// `decided` holds every claim read that has a holder; `wanted` is nothing for a tenant that has ended. To
// tell what is unwanted, `decided` must hold the claims with this identity that `wanted` does not name.
ClaimsStanding claims_of(const TenantIdentity& identity, const std::optional<NamedTenant>& wanted, const std::map<std::string, TenantIdentity>& decided);

// Each host with the tenant that serves it, for a HostTable (names/route.h): one that wants the host and has
// its claim. A host whose claim waits is served by nobody yet, and one its holder has dropped no longer.
std::map<std::string, std::string> hosts_served(const std::map<TenantIdentity, NamedTenant>& tenants, const std::map<std::string, TenantIdentity>& decided);

}  // namespace aonbharr::names
