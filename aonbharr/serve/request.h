//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What every handler reads of a request before its own work, and the answers they give alike:
// the Host names the tenant (RFC 9112 3.2, RFC 9110 15.5.20) and the target's path is brought to its
// normal form. Once the tenant is known a handler answers through its Reply, which puts the tenant's
// headers on whatever the answer is. Pure code over the exchange; it waits on nothing.

#include <cstdint>
#include <functional>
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
// The answer to a key that did not grant: its status and challenge (upload_key.h).
dannan::http::Response key_refused(KeyEnd end);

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

// The stamp is a string: it is past the whole numbers a JSON reader keeps exactly.
dannan::json::object version_of(const dagda::heads::RegisterVersion& version);

// The way to answer an exchange whose tenant is known: each answer begun here, a refusal as much as a
// file, carries the headers the tenant's record gives.
class Reply {
 public:
  Reply(std::shared_ptr<dannan::http::Exchange> exchange, std::shared_ptr<const names::Tenant> tenant);

  void respond(dannan::http::Response response) const;
  void refuse(dannan::http::Status status, std::string_view reason) const;
  void try_again(std::string_view reason) const;
  void begin(dannan::http::Status status, dannan::http::Headers headers, uint64_t length, std::function<void(bool ok)> ready) const;

  // For its head, its body, and the rest of an answer begun here.
  dannan::http::Exchange& exchange() const { return *_exchange; }

 private:
  void add_headers(dannan::http::Headers& headers) const;

  std::shared_ptr<dannan::http::Exchange> _exchange;
  std::shared_ptr<const names::Tenant> _tenant;
};

struct Target {
  Reply reply;
  std::string tenant;                           // its id
  std::shared_ptr<const names::Tenant> record;  // never null
  std::string path;                             // in normal form
  std::string query;                            // as sent, its `?` included; empty when there was none
};

// Nothing when the request has no target here, and then it has been answered: 400 for a Host that is
// not there exactly once or a path with no normal form, 414 for a target past `line_bytes`, the
// operator's header line, 503 while `tenants` is null, 421 for a Host
// no tenant owns.
std::optional<Target> read_target(const std::shared_ptr<dannan::http::Exchange>& exchange, std::shared_ptr<const names::Tenants> tenants,
                                  std::size_t line_bytes);

}  // namespace aonbharr::serve
