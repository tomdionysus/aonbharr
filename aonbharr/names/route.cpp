//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/route.h"

#include <cstdint>
#include <utility>

#include "aonbharr/names/path.h"

namespace aonbharr::names {
namespace {

// RFC 3986 3.2.3: any digits, none included; more than five cannot be a port.
bool is_port(std::string_view port) {
  if (port.size() > 5) return false;
  uint32_t value = 0;
  for (const char c : port) {
    if (c < '0' || c > '9') return false;
    value = value * 10 + static_cast<uint32_t>(c - '0');
  }
  return value <= 65535;
}

}  // namespace

HostTable::HostTable(const std::map<std::string, Tenant>& tenants) {
  std::map<std::string, std::vector<std::string>> claims;
  for (const auto& [id, tenant] : tenants)
    for (const auto& host : tenant.hosts) claims[host].push_back(id);
  for (auto& [host, ids] : claims) {
    if (ids.size() == 1)
      _owner.emplace(host, ids.front());
    else
      _conflicts.push_back(HostConflict{host, std::move(ids)});
  }
}

std::optional<std::string> HostTable::select(std::string_view field) const {
  if (field.size() > host_field_max_bytes) return std::nullopt;
  const std::size_t colon = field.find(':');
  if (colon != std::string_view::npos && !is_port(field.substr(colon + 1))) return std::nullopt;
  std::string host(field.substr(0, colon));
  for (char& c : host)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  if (!host.empty() && host.back() == '.') host.pop_back();
  // A wildcard is a record's, never a request's.
  if (host.find('*') != std::string::npos || !is_host(host)) return std::nullopt;
  if (const auto exact = _owner.find(host); exact != _owner.end()) return exact->second;
  const std::size_t dot = host.find('.');
  if (dot == std::string::npos) return std::nullopt;
  if (const auto wild = _owner.find("*" + host.substr(dot)); wild != _owner.end()) return wild->second;
  return std::nullopt;
}

ReadPlan plan_read(const std::string& path, const std::string& index) {
  ReadPlan plan{path, std::nullopt, false};
  if (index.empty()) return plan;
  const bool directory = !path.empty() && path.back() == '/';
  std::string second = directory ? path + index : path + "/" + index;
  if (second.size() > path_max_bytes) return plan;
  plan.second = std::move(second);
  plan.second_redirects = !directory;
  return plan;
}

bool scope_covers(std::string_view scope, std::string_view path) {
  if (scope.empty() || !path.starts_with(scope)) return false;
  return scope.back() == '/' || path.size() == scope.size() || path[scope.size()] == '/';
}

}  // namespace aonbharr::names
