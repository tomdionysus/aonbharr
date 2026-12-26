//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The names tenants hold, each a decided key of its own whose value is the tenant's identity
// (TODO/2026-12-26-cluster-conformance.md, "Tenants"): its name, and each host it serves. A tenant's
// fields say what it wants (names/tenant_fields.h) and its claims say what it has. The first decided
// holds a claim, and only the tenant that has it gives it up.
//
// Pure: where each claim stands, worked out from what was read.

#include <cstdint>
#include <map>
#include <optional>
#include <set>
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
  // Its own and no longer wanted. One node may not have heard yet that another wants it, so only the change
  // that drops a claim gives it up, or any node once the tenant has ended.
  std::vector<std::string> unwanted;
};

// `decided` holds every claim read that has a holder; `wanted` is nothing for a tenant that has ended. To
// tell what is unwanted, `decided` must hold the claims with this identity that `wanted` does not name.
ClaimsStanding claims_of(const TenantIdentity& identity, const std::optional<NamedTenant>& wanted, const std::map<std::string, TenantIdentity>& decided);

// The claims that tenants other than `identity` want, by what this node holds: an old name among them is
// let go at once (names/tenant_claiming.h).
std::set<std::string> claims_others_want(const TenantIdentity& identity, const std::map<TenantIdentity, NamedTenant>& tenants);

// The claims that tenants which have ended still have, by tenant. An end is never undone, so any node may
// give these up, where the claims of a tenant that stands are given up only by the change that drops them.
std::map<TenantIdentity, std::vector<std::string>> claims_of_the_ended(const std::set<TenantIdentity>& ended,
                                                                       const std::map<std::string, TenantIdentity>& decided);

// Each host with the tenant that serves it, for a HostTable (names/route.h): one that wants the host and has
// its claim. A host whose claim waits is served by nobody yet, and one its holder has dropped no longer.
std::map<std::string, std::string> hosts_served(const std::map<TenantIdentity, NamedTenant>& tenants, const std::map<std::string, TenantIdentity>& decided);

}  // namespace aonbharr::names
