//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The files served: a GET or HEAD answered from the namespace and the store. The Host names the
// tenant, the path in normal form is looked up by the index rule, and a found entry is answered
// with its fields; a GET then reads its object whole and writes it a piece at a time, so a slow
// reader holds one piece beyond the object. A HEAD reads nothing from the store. The design is the
// note TODO/2026-12-07-namespace-and-entries.md, "Serving an entry".
//
// What it answers when there is no file to give: 400 for a path with no normal form or a Host that
// is not there exactly once (RFC 9112 3.2), 421 for a Host no tenant owns (RFC 9110 15.5.20), 404,
// 301 to the directory's path, 401 for an entry that is not for everyone, 500 for a register or an
// object that is not what it should be and for a file whose object no member holds any more, each
// logged, and 503 with Retry-After while the tenants are not loaded, the store cannot answer in time,
// or no copy of the object is in reach.
//
// HTTP's own mechanics (framing, HEAD's missing body, deadlines on the client) are Dannan's. The
// lookup is control work (law 1) and the read is the client's work (law 2); every call to the store
// is asynchronous with a deadline, and its completion runs on the executor given.
//
// Lifecycle: the composition root makes it once the namespace is there, stops the HTTP server
// first, then this, then the namespace. Once stop() has returned it calls neither the store nor the
// namespace again. It stops nothing it was handed.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>

#include "aonbharr/names/namespace.h"
#include "aonbharr/names/tenant_loader.h"
#include "aonbharr/serve/field_text.h"
#include "aonbharr/serve/object_reads.h"
#include "dannan/http/server.h"
#include "dannan/status/log.h"

namespace aonbharr::serve {

struct FilesOptions {
  // The read of an object. With the namespace's own deadline it stays under the route's idle bound
  // of 30 s, so a store too slow is a 503 and not a closed connection.
  std::chrono::milliseconds read_deadline{15000};
  std::size_t piece_bytes = 256 * 1024;                // written to the client at once; at least 1
  std::size_t line_bytes = header_line_default_bytes;  // the request target's bound, past it 414; at least 1
};

class Files {
 public:
  // The tenants in force, null before the first load. Called on any thread.
  using CurrentTenants = std::function<std::shared_ptr<const names::Tenants>()>;

  // `objects`, `names`, what `tenants` reads and the executor's context outlive the files' stop().
  // Throws std::invalid_argument for options out of bounds.
  Files(ObjectReads& objects, names::Namespace& names, CurrentTenants tenants, boost::asio::any_io_executor executor, dannan::status::ScopedLogger log,
        FilesOptions options);
  // Stops it, if it was not.
  ~Files();
  Files(const Files&) = delete;
  Files& operator=(const Files&) = delete;

  // Adds GET and HEAD of every path; a route that should come first is added before.
  void add_routes(dannan::http::Router& router);
  // Every request after it is answered 503. Any thread; one lock, held for no wait.
  void stop();

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::serve
