//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The admin API's own resources, on the operations server, in the common shape of Tir Admin's
// contract (../tir-admin/docs/admin-api.md) and as aonbharr/admin/openapi.json describes them (the
// note TODO/2026-12-14-admin-api.md). They stand on Dannan's admin kit (dannan::admin::Api), which
// checks the credential and the scope, answers CORS, bounds each request's time and body, gives errors
// their shape and serves what is common to every service, openapi.json among it.
//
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
// The listing is one directory: its files, and each subdirectory once, as an item of its path alone,
// ending in `/`. A subdirectory is stepped over by asking the namespace to go on from its path and
// 0x7f, which sorts after every key beneath it, as a key holds printable ASCII alone; so a step costs
// one seek, not the subdirectory's contents. A page holds `limit` items, or fewer with a `next` once
// it has visited `listing_visits` keys, so that a sparse filter is bounded work a request.
//
// A write is the intake's (names/tenant_intake.h): POST adds a tenant, PUT gives its settings whole
// and needs If-Match, its tags compared strongly with the record the members hold, `*` any. The body,
// at most `body_bytes`, is read whole and parsed strictly: every field the contract's NewTenant or
// TenantSettings names, and no other. The answer waits for the intake's, at most `write_wait`: past it
// the kit answers 503 `timed_out`, as for an unknown one. Made is 201 or 200 with the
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
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

#include "aonbharr/names/namespace.h"
#include "aonbharr/names/tenant_intake.h"
#include "aonbharr/names/tenant_loader.h"
#include "aonbharr/serve/listing_query.h"
#include "dannan/admin/api.h"
#include "dannan/json/json.h"
#include "dannan/status/log.h"

namespace aonbharr::serve {

inline constexpr std::string_view read_scope = "aonbharr:read";
inline constexpr std::string_view admin_scope = "aonbharr:admin";

// The OpenAPI 3.1 document of `/api/v1/` (aonbharr/admin/openapi.json), its version this build's.
dannan::json::object admin_document();
// Its component schemas, by name, for the kit's ApiOptions::schemas: the document it serves refers to them.
dannan::json::object admin_schemas();
// What the document says of one of its routes (`path` as the document has it, under `/api/v1/`), for the
// kit to serve: the kit's `components` holds schemas alone, so a parameter referred to is written out, and
// the path's captures and the `default` answer are the kit's own, so neither is given. `limit` is stated as
// `bounds` has it.
dannan::admin::RouteOptions route_options(const dannan::json::object& document, std::string_view path, std::string_view method, const ListingBounds& bounds);

struct AdminOptions {
  ListingBounds bounds;                 // a page's items: 100 unless asked, at most 1000
  std::size_t listing_visits = 100000;  // keys visited for one page, at most
  uint64_t body_bytes = 1 << 20;        // a write's body, at most; past it 413
  // How long a write's route waits for the intake: past the intake's own deadline, so that its answer
  // is the one given.
  std::chrono::milliseconds write_wait = names::TenantIntakeOptions{}.request_deadline + std::chrono::seconds(5);
};

// Asks for a tenant write: names::TenantIntake::request's shape. Called on any thread; `done` is
// posted to the executor given, once.
using RequestWrite = std::function<void(names::TenantWrite asked, boost::asio::any_io_executor executor, std::function<void(names::TenantWritten)> done)>;

class AdminApi {
 public:
  // The tenants in force, null before the first load. Called on any thread.
  using CurrentTenants = std::function<std::shared_ptr<const names::Tenants>()>;

  // Why there are none, in words for a caller who holds the read scope. Called on any thread, with a
  // lock held: waits on nothing.
  using NotLoaded = std::function<std::string()>;

  // `names` and what `tenants`, `not_loaded` and `write` call outlive this one's stop().
  AdminApi(names::Namespace& names, CurrentTenants tenants, NotLoaded not_loaded, RequestWrite write, AdminOptions options, dannan::status::ScopedLogger log);
  // Stops it, if it was not.
  ~AdminApi();
  AdminApi(const AdminApi&) = delete;
  AdminApi& operator=(const AdminApi&) = delete;

  // Its routes, each with its scope; before the kit's install().
  void add_routes(dannan::admin::Api& api);
  // Every request after it that needs the namespace is answered 503. Any thread; one lock, held for
  // no wait.
  void stop();

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::serve
