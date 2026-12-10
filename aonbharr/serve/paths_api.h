//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The first of the HTTP API, on the operations server (the note
// TODO/2026-12-07-namespace-and-entries.md, "Operating"): a tenant's paths, listed under one of the
// tenant's own keys and within that key's scope, and the OpenAPI document that describes it.
//
//   GET /api/v1/tenants/{tenant}/paths?under=/docs/&after=<next>
//   GET /api/v1/openapi.json
//
// `under` is a directory's path, ending in `/`, so that what a listing holds is what a scope covers:
// a bare prefix `/site` would reach `/sites`. It is `/` when not given. A page is as many as the
// namespace visits at once, and may hold fewer, or none, with `next` still there: the listing is
// whole when a page has no `next`. The query is untrusted input: a name not known, a name twice and a
// value not understood are each a 400. A tenant that is not there is answered as a key that opens
// nothing, so that tenants cannot be found by asking.
//
// It is control work (law 1): one bounded page a request, with the namespace's deadline.
//
// Lifecycle: the composition root makes it once the namespace is there, stops the HTTP server first,
// then this, then the namespace. Once stop() has returned it calls the namespace no more. It stops
// nothing it was handed.

#include <boost/asio/any_io_executor.hpp>
#include <functional>
#include <memory>

#include "aonbharr/names/namespace.h"
#include "aonbharr/names/tenant_loader.h"
#include "dannan/http/server.h"
#include "dannan/json/json.h"
#include "dannan/status/log.h"

namespace aonbharr::serve {

// The OpenAPI 3.1 document of `/api/v1/`, its version this build's.
dannan::json::object paths_api_document();

class PathsApi {
 public:
  // The tenants in force, null before the first load. Called on any thread.
  using CurrentTenants = std::function<std::shared_ptr<const names::Tenants>()>;

  // `names`, what `tenants` reads and the executor's context outlive this one's stop().
  PathsApi(names::Namespace& names, CurrentTenants tenants, boost::asio::any_io_executor executor, dannan::status::ScopedLogger log);
  // Stops it, if it was not.
  ~PathsApi();
  PathsApi(const PathsApi&) = delete;
  PathsApi& operator=(const PathsApi&) = delete;

  void add_routes(dannan::http::Router& router);
  // Every listing after it is answered 503. Any thread; one lock, held for no wait.
  void stop();

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::serve
