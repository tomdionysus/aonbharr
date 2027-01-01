//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The admin API's administrators: the tokens and trusted issuers of the merged space of
// node/administrators.h (TODO/2027-01-01-administrators-route.md), on Dannan's admin kit, by the stack's
// contract (../tir-admin/docs/admin-api.md, "Changes").
//
//   GET /api/v1/administrators            aonbharr:admin
//   GET /api/v1/administrators/{key}      aonbharr:admin
//   PUT /api/v1/administrators/{key}      aonbharr:admin
//   DELETE /api/v1/administrators/{key}   aonbharr:admin
//   GET /api/v1/issuers                   aonbharr:admin
//   GET /api/v1/issuers/{id}              aonbharr:admin
//   POST /api/v1/issuers                  aonbharr:admin
//   PUT /api/v1/issuers/{id}              aonbharr:admin
//   DELETE /api/v1/issuers/{id}           aonbharr:admin
//
// `{key}` is a token's SHA3-256 in lower-case hexadecimal: the route takes the hash, never the token. An
// issuer's `{id}` is drawn here. A withdrawal is final: its marker is never removed, beats any change of the
// record made anywhere before or after; a record withdrawn answers 404 `aonbharr.withdrawn` to a GET and 409
// to a PUT from then on (the contract's error table has no 410). There is no guard
// on the last administrator; a withdrawal, and a change that takes `aonbharr:admin` away, say what this
// node's view still holds (`remaining`). A record that cannot be read grants nothing, is listed by its key as
// `unreadable`, and can be withdrawn.
//
// A write is judged by what this node holds and never refused because other nodes are out of reach; one
// short of its spread has succeeded and says so (serve/spread.h). While this node's copy is not whole, a
// read is answered 503 with the reason, never a short list, and a write goes through and says
// `"whole": false`. If-Match is refused on a merged record (412), and If-Held until it can be kept (400, until Dannan 0.16.0).
//
// It is control work (law 1): each request is one read and at most one write of the space, each with a
// deadline, and nothing is queued (law 4).
//
// Lifecycle: the composition root stops the HTTP server first, then this, then what it was handed.

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "aonbharr/node/administrators.h"
#include "aonbharr/node/administrators_space.h"
#include "aonbharr/serve/listing_query.h"
#include "dannan/admin/api.h"
#include "dannan/status/log.h"

namespace aonbharr::serve {

inline const std::string administrators_route = "/api/v1/administrators";
inline const std::string issuers_route = "/api/v1/issuers";

struct AdministratorsApiOptions {
  ListingBounds bounds;                       // a page's items: 100 unless asked, at most 1000
  uint64_t body_bytes = 1 << 20;              // a write's body, at most; past it 413
  std::chrono::milliseconds deadline{10000};  // of each call on the space
};

class AdministratorsApi {
 public:
  // A new issuer's identity, at random. Called on any thread.
  using DrawIssuer = std::function<node::IssuerIdentity()>;
  // Why this node's copy of the space may not be whole, or nothing when it is (node/held_administrators.h's
  // `lacking`). Asked before the space is read; waits on nothing.
  using Lacking = std::function<std::optional<std::string>()>;

  // `space` outlives this and every call it was given.
  AdministratorsApi(node::AdministratorsSpace& space, Lacking lacking, DrawIssuer draw, AdministratorsApiOptions options, dannan::status::ScopedLogger log);
  ~AdministratorsApi();
  AdministratorsApi(const AdministratorsApi&) = delete;
  AdministratorsApi& operator=(const AdministratorsApi&) = delete;

  void add_routes(dannan::admin::Api& api);
  // From its return no call reaches the space; those in hand are answered.
  void stop();

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::serve
