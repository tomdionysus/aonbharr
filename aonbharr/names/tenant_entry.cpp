//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_entry.h"

#include <algorithm>
#include <string>
#include <vector>

#include "aonbharr/names/tenant_holding.h"

namespace aonbharr::names {

dannan::identity::Hash256 digest_of(const dagda::heads::Register& read) { return entry_digest(dagda::heads::RegisterMap::tokens(read)); }

TenantEntry tenant_entry(const dagda::heads::Register& read) {
  std::vector<Tenant> records{decode_tenant(read.value)};
  for (const auto& sibling : read.siblings) records.push_back(decode_tenant(sibling.value));
  return {standing_tenant(records), records.size(), std::ranges::any_of(records, is_retired), digest_of(read)};
}

std::string why_not_written(const TenantEntry& held, const Tenant& wanted) {
  if (held.retired && !is_retired(wanted)) return "the tenant is retired, and a retired tenant is not brought back";
  if (!held.retired && held.records > 1 && is_retired(wanted)) {
    return "the tenant holds " + std::to_string(held.records) + " records with no key in common, and settling them would retire it: name a host in the change";
  }
  return {};
}

std::size_t bytes_held(const dagda::heads::Register& read) noexcept {
  auto out = read.value.size();
  for (const auto& sibling : read.siblings) out += sibling.value.size();
  return out;
}

}  // namespace aonbharr::names
