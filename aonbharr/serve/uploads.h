//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Uploads: a PUT of a whole entry at its path, and a DELETE of one (the specification, 5.4). The
// design is the note TODO/2026-12-07-namespace-and-entries.md, "Upload" and "The PUT".
//
// Whatever can refuse an upload refuses it from its head, before its body is read, so a client that
// asked with `Expect: 100-continue` never sends one. The body then goes to the spool a piece at a
// time, the next asked for once the last is written. When it is whole and its digest agrees, the
// object is written at the tenant's durability and one commit names it, and only then is the upload
// answered, with the evidence of both. A commit that does not finish is written and committed again,
// `tries_max` times in all, each on condition that the path holds what the first found there, or that
// upload's own record, told by the id its entry carries; nothing else is tried again here, as a PUT is the client's to repeat.
//
// Reading the body is the client's work (law 2). An object is in memory only while it is written, at
// most `writing_max` of them at once (law 4); the uploads behind them wait in order, on disk and
// within the spool's bounds. A write begins only within its deadline, and one that waited past it is
// answered 503.
//
// Lifecycle: the composition root makes it once the namespace and the spool are there, stops the HTTP
// server first, then this, then the namespace. Once stop() has returned it begins no more work of the
// store, the namespace or the spool. It stops nothing it was handed.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

#include "aonbharr/names/namespace.h"
#include "aonbharr/names/tenant_loader.h"
#include "aonbharr/serve/field_text.h"
#include "aonbharr/serve/spool.h"
#include "dagda/context.h"
#include "dannan/contract/time_source.h"
#include "dannan/http/server.h"
#include "dannan/status/log.h"

namespace aonbharr::serve {

struct UploadsOptions {
  std::uint64_t extent_bytes = 0;        // the store's extent, the largest object: at least 1
  std::size_t piece_bytes = 256 * 1024;  // read from the client and the spool at once; at least 1
  std::size_t writing_max = 4;           // objects in memory at once; at least 1
  std::size_t tries_max = 3;             // of the write and its commit; at least 1
  // From the body being whole. No write or commit begins past it; a commit then has the namespace's
  // own deadline, and the two together stay under `idle`, so a slow store is a 503 and not a closed
  // connection. Far below the 5 minutes at which the store may collect an object not yet named.
  std::chrono::milliseconds write_deadline{45000};
  std::chrono::milliseconds idle{60000};  // the routes' idle bound; past `write_deadline`
  // What an upload stores or keys of its head (its target, Content-Type, Cache-Control and digests),
  // each within one line; at least 1.
  std::size_t line_bytes = header_line_default_bytes;
};

class Uploads {
 public:
  // The tenants in force, null before the first load. Called on any thread.
  using CurrentTenants = std::function<std::shared_ptr<const names::Tenants>()>;

  // An id no other upload has, never all zeros. Called on any thread.
  using NewUploadId = std::function<names::UploadId()>;

  // Everything handed in by reference, what `tenants` reads and the executor's context outlive the
  // uploads' stop(). Throws std::invalid_argument for options out of bounds.
  Uploads(dagda::Context& store, names::Namespace& names, Spool& spool, CurrentTenants tenants, boost::asio::any_io_executor executor,
          const dannan::contract::TimeSource& time, const dannan::contract::WallClock& wall, NewUploadId new_id, dannan::status::ScopedLogger log,
          UploadsOptions options);
  // Stops it, if it was not.
  ~Uploads();
  Uploads(const Uploads&) = delete;
  Uploads& operator=(const Uploads&) = delete;

  // Adds PUT and DELETE of every path; a route that should come first is added before.
  void add_routes(dannan::http::Router& router);
  // Cancels the writes in flight; every upload not yet committed is answered 503, one whose client has
  // still to send the rest of its body at once. Any thread; one lock, held for no wait.
  void stop();

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::serve
