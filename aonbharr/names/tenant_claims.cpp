//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_claims.h"

namespace aonbharr::names {

std::string name_key(std::string_view name) { return "name/" + std::string(name); }
std::string host_key(std::string_view host) { return "host/" + std::string(host); }

std::string_view claim_state_name(ClaimState state) {
  switch (state) {
    case ClaimState::confirmed:
      return "confirmed";
    case ClaimState::waiting:
      return "waiting";
    case ClaimState::taken_by_another:
      return "taken by another";
  }
  return {};
}

ClaimsStanding claims_of(const TenantIdentity& identity, const std::optional<NamedTenant>& wanted, const std::map<std::string, TenantIdentity>& decided) {
  ClaimsStanding out;
  const auto want = [&](const std::string& key) {
    const auto holder = decided.find(key);
    if (holder == decided.end()) {
      out.states.emplace(key, ClaimState::waiting);
      out.to_take.push_back(key);
    } else {
      out.states.emplace(key, holder->second == identity ? ClaimState::confirmed : ClaimState::taken_by_another);
    }
  };
  if (wanted) {
    for (const auto& host : wanted->record.hosts) want(host_key(host));
    want(name_key(wanted->name));
  }
  for (const auto& [key, holder] : decided)
    if (holder == identity && !out.states.contains(key)) out.unwanted.push_back(key);
  return out;
}

std::set<std::string> claims_others_want(const TenantIdentity& identity, const std::map<TenantIdentity, NamedTenant>& tenants) {
  std::set<std::string> out;
  for (const auto& [other, tenant] : tenants) {
    if (other == identity) continue;
    out.insert(name_key(tenant.name));
    for (const auto& host : tenant.record.hosts) out.insert(host_key(host));
  }
  return out;
}

std::map<TenantIdentity, std::vector<std::string>> claims_of_the_ended(const std::set<TenantIdentity>& ended,
                                                                       const std::map<std::string, TenantIdentity>& decided) {
  std::map<TenantIdentity, std::vector<std::string>> out;
  for (const auto& [key, holder] : decided)
    if (ended.contains(holder)) out[holder].push_back(key);
  return out;
}

std::map<std::string, std::string> hosts_served(const std::map<TenantIdentity, NamedTenant>& tenants, const std::map<std::string, TenantIdentity>& decided) {
  std::map<std::string, std::string> out;
  for (const auto& [identity, tenant] : tenants)
    for (const auto& host : tenant.record.hosts)
      if (const auto holder = decided.find(host_key(host)); holder != decided.end() && holder->second == identity) out.emplace(host, identity_text(identity));
  return out;
}

}  // namespace aonbharr::names
