//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A request's Host field, through the host table. Nothing may escape it, and a tenant is selected
// only for a field that names one of the table's hosts, or a host one of its wildcards covers.

#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/route.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::names;

void check(std::span<const uint8_t> data) {
  Tenant acme;
  acme.hosts = {"example.org", "www.example.org"};
  Tenant wild;
  wild.hosts = {"*.example.org"};
  const HostTable hosts({{"acme", acme}, {"wild", wild}});
  const std::string_view field(reinterpret_cast<const char*>(data.data()), data.size());
  const auto tenant = hosts.select(field);
  if (!tenant) return;
  if (*tenant != "acme" && *tenant != "wild") throw std::logic_error("host: a tenant the table does not hold");
  if (field.size() > host_field_max_bytes) throw std::logic_error("host: a field past the bound selected");
}

std::vector<dannan::net::Bytes> seeds() {
  std::vector<dannan::net::Bytes> out;
  for (const std::string field : {"example.org", "WWW.Example.org.:443", "a.example.org", "[::1]:80", "example.org:65536"})
    out.emplace_back(field.begin(), field.end());
  return out;
}

const dannan::fuzz::Registration registration("host", check, seeds);

}  // namespace
