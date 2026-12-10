//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What every handler reads of a request before its own work, and the answers they give alike:
// the Host names the tenant (RFC 9112 3.2, RFC 9110 15.5.20) and the target's path is brought to its
// normal form. Pure code over the exchange; it waits on nothing.

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/tenant_loader.h"
#include "aonbharr/serve/upload_key.h"
#include "dannan/http/server.h"
#include "dannan/json/json.h"

namespace aonbharr::serve {

// An answer with no file in it: its reason as plain text.
dannan::http::Response plain(dannan::http::Status status, std::string_view reason);
void refuse(dannan::http::Exchange& exchange, dannan::http::Status status, std::string_view reason);
// 503 with Retry-After.
void try_again(dannan::http::Exchange& exchange, std::string_view reason);

// The strong validator of what an entry serves (RFC 9110 8.8.3): its object's id, quoted.
std::string entity_tag(const names::Entry& entry);

// A field's lines, in the order received.
template <class Name>
std::vector<std::string_view> lines(const dannan::http::Request& head, const Name& name) {
  std::vector<std::string_view> out;
  const auto range = head.equal_range(name);
  for (auto at = range.first; at != range.second; ++at) out.emplace_back(at->value().data(), at->value().size());
  return out;
}

// The answer to a key that did not grant: its status and challenge (upload_key.h).
void refuse_key(dannan::http::Exchange& exchange, KeyEnd end);

// The stamp is a string: it is past the whole numbers a JSON reader keeps exactly.
dannan::json::object version_of(const dagda::heads::RegisterVersion& version);

struct Target {
  std::shared_ptr<const names::Tenants> tenants;
  std::string tenant;                     // its id
  const names::Tenant* record = nullptr;  // its record in `tenants`
  std::string path;                       // in normal form
  std::string query;                      // as sent, its `?` included; empty when there was none
};

// Nothing when the request has no target here, and then it has been answered: 400 for a Host that is
// not there exactly once or a path with no normal form, 503 while `tenants` is null, 421 for a Host
// no tenant owns.
std::optional<Target> read_target(dannan::http::Exchange& exchange, std::shared_ptr<const names::Tenants> tenants);

}  // namespace aonbharr::serve
