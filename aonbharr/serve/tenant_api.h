//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The admin API's tenants as merged fields with decided claims (names/tenant_writes.h, the note
// TODO/2026-12-26-cluster-conformance.md, "Tenants"), on Dannan's admin kit, by the stack's contract
// (../tir-admin/docs/admin-api.md, "Changes"). The daemon serves serve/admin_api.h's tenant routes until
// Dagda's merged and decided spaces can be bound; these take their place.
//
//   GET /api/v1/tenants                 aonbharr:read
//   GET /api/v1/tenants/{tenant}        aonbharr:read
//   POST /api/v1/tenants                aonbharr:admin
//   PUT /api/v1/tenants/{tenant}        aonbharr:admin
//   DELETE /api/v1/tenants/{tenant}     aonbharr:admin
//
// `{tenant}` and `id` are the tenant's identity, in hexadecimal; its name is a setting. A tenant says where
// each claim it asks for stands, the same after a GET as after a write; a GET decides nothing. One that cannot
// be read whole here is its `id` and `unreadable`, with no tag, and can still be ended.
//
// A write is judged by what this node holds and never refused because other nodes are out of reach. One that
// fewer nodes hold than it is meant for has succeeded and says so (serve/spread.h), and the log names the
// nodes not known to hold it. A tag in If-Match is refused, as no node can promise that nobody else changed a
// merged object; If-Held asks that this node hold what
// was read, and else the answer is 412 with nothing written.
//
// It is control work (law 1): each request is one call of the writes or the claiming, which wait on nothing
// without a deadline and queue nothing (law 4).
//
// Lifecycle: the composition root stops the HTTP server first, then this, then what it was handed.

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>

#include "aonbharr/names/tenant_claiming.h"
#include "aonbharr/names/tenant_writes.h"
#include "aonbharr/serve/listing_query.h"
#include "dannan/admin/api.h"
#include "dannan/status/log.h"

namespace aonbharr::serve {

struct TenantApiOptions {
  ListingBounds bounds;           // a page's items: 100 unless asked, at most 1000
  uint64_t body_bytes = 1 << 20;  // a write's body, at most; past it 413
  // How long a write's route waits: the reading, the write, and three calls for its claims. Past it the kit
  // answers 503 `timed_out`, as for a write whose end was not learnt.
  std::chrono::milliseconds write_wait = 5 * names::TenantWritesOptions{}.deadline;
};

class TenantApi {
 public:
  // A new tenant's identity, at random. Called on any thread.
  using DrawIdentity = std::function<names::TenantIdentity()>;

  // `writes`, `claiming` and what `draw` calls outlive this one's stop().
  TenantApi(names::TenantWrites& writes, names::TenantClaiming& claiming, DrawIdentity draw, TenantApiOptions options, dannan::status::ScopedLogger log);
  // Stops it, if it was not.
  ~TenantApi();
  TenantApi(const TenantApi&) = delete;
  TenantApi& operator=(const TenantApi&) = delete;

  // Its routes, each with its scope; before the kit's install().
  void add_routes(dannan::admin::Api& api);
  // Every request after it is answered 503. Any thread; one lock, held for no wait.
  void stop();

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::serve
