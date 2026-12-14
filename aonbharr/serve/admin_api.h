//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The admin API's own resources, on the operations server, in the common shape of Tir Admin's
// contract (../tir-admin/docs/admin-api.md) and as aonbharr/admin/openapi.json describes them (the
// note TODO/2026-12-14-admin-api.md). What is common to every service (whoami, cluster, node, CORS,
// the verifier) is Dannan's kit, and is not written here.
//
//   GET /api/v1/openapi.json                   aonbharr:read
//   GET /api/v1/tenants                        aonbharr:read
//   GET /api/v1/tenants/{tenant}               aonbharr:read
//   GET /api/v1/tenants/{tenant}/paths         aonbharr:read
//   POST /api/v1/tenants                       aonbharr:admin
//   PUT /api/v1/tenants/{tenant}               aonbharr:admin
//
// The tenants are those in force, as the loader last read them; before its first load a tenant
// route is 503 `busy`. They are held whole, so their list is sorted and filtered whole on every
// field the shape names (listing_query.h), then paged. A tenant answers with a strong ETag, the
// SHA-256 of its record's encoding; its upload keys show their id and scope, never the verifier.
//
// Every request is checked by an AdminCheck: no credential, or one that does not resolve, is 401
// `unauthorized` with the Bearer challenge; one without the route's scope is 403 `forbidden`. Every
// answer carries `Cache-Control: no-store`, and every error the contract's envelope. No route, and a
// method a route does not take, is 404 `not_found`; HEAD is answered as GET.
//
// The listing is one directory: its files, and each subdirectory once, as an item of its path alone,
// ending in `/`. A subdirectory is stepped over by asking the namespace to go on from its path and
// 0x7f, which sorts after every key beneath it, as a key holds printable ASCII alone; so a step costs
// one seek, not the subdirectory's contents. A page holds `limit` items, or fewer with a `next` once
// it has visited `listing_visits` keys, so that a sparse filter is bounded work a request.
//
// A write is the intake's (names/tenant_intake.h): POST adds a tenant, PUT gives its settings whole
// and needs If-Match, its tags compared strongly with the record the members hold, `*` any. The body,
// at most `body_bytes`, is read whole and parsed strictly: every field the contract's NewTenant or
// TenantSettings names, and no other. The answer waits for the intake's: made is 201 or 200 with the
// tenant and its tag; duplicate 409, absent 404, changed 412, refused 400; busy, unavailable and
// unknown 503 with Retry-After, as whether an unknown write landed is learned with GET.
//
// It is control work (law 1): a bounded number of namespace pages a request, each with the
// namespace's deadline.
//
// Lifecycle: the composition root makes it once the namespace is there, stops the HTTP server first,
// then this, then the namespace. Once stop() has returned it calls the namespace no more. It stops
// nothing it was handed.

#include <boost/asio/any_io_executor.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/namespace.h"
#include "aonbharr/names/tenant_intake.h"
#include "aonbharr/names/tenant_loader.h"
#include "aonbharr/serve/listing_query.h"
#include "dannan/http/server.h"
#include "dannan/json/json.h"
#include "dannan/status/log.h"

namespace aonbharr::serve {

inline constexpr std::string_view read_scope = "aonbharr:read";
inline constexpr std::string_view admin_scope = "aonbharr:admin";

// Who made a request, as its credential resolved.
struct Caller {
  std::string subject;
  std::optional<std::string> name;
  std::vector<std::string> scopes;

  bool holds(std::string_view scope) const;
};

// Resolves a request's credential. The port Dannan's verifier takes the place of when its kit lands,
// kept to the one call that verifier makes. Called on the connection's strand; waits on nothing.
class AdminCheck {
 public:
  virtual ~AdminCheck() = default;
  // The caller, or nothing for no credential or one that does not resolve.
  virtual std::optional<Caller> check(const dannan::http::Request& head) const = 0;
};

// The OpenAPI 3.1 document of `/api/v1/` (aonbharr/admin/openapi.json), its version this build's.
dannan::json::object admin_document();

// The contract's error: `{"error":{"code","message"}}`, with `Cache-Control: no-store`.
dannan::http::Response admin_error(dannan::http::Status status, std::string_view code, std::string_view message);
// The body of the HTTP core's own answers on the operations server (ServerOptions::error_body), as
// the contract's envelope.
dannan::http::Response admin_core_error(dannan::http::Status status, const std::string& reason);

struct AdminOptions {
  ListingBounds bounds;                 // a page's items: 100 unless asked, at most 1000
  std::size_t listing_visits = 100000;  // keys visited for one page, at most
  uint64_t body_bytes = 1 << 20;        // a write's body, at most; past it 413
};

// Asks for a tenant write: names::TenantIntake::request's shape. Called on any thread; `done` is
// posted to the executor given, once.
using RequestWrite = std::function<void(names::TenantWrite asked, boost::asio::any_io_executor executor, std::function<void(names::TenantWritten)> done)>;

class AdminApi {
 public:
  // The tenants in force, null before the first load. Called on any thread.
  using CurrentTenants = std::function<std::shared_ptr<const names::Tenants>()>;

  // `names`, `check`, what `tenants` and `write` call and the executor's context outlive this one's
  // stop().
  AdminApi(names::Namespace& names, CurrentTenants tenants, RequestWrite write, const AdminCheck& check, AdminOptions options,
           boost::asio::any_io_executor executor, dannan::status::ScopedLogger log);
  // Stops it, if it was not.
  ~AdminApi();
  AdminApi(const AdminApi&) = delete;
  AdminApi& operator=(const AdminApi&) = delete;

  // Its routes, and the router's fallback.
  void add_routes(dannan::http::Router& router);
  // Every request after it that needs the namespace is answered 503. Any thread; one lock, held for
  // no wait.
  void stop();

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::serve
