//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Takes up the files an operator leaves for the daemon (names/tenant_order.h) and has TenantWrites make what
// they ask: tenants to add, and changes to them. No other member is asked, so a node alone takes them up
// too. The directory is looked at when take_up() says so, never polled, and a tenant is added before it is
// changed.
//
// A file goes only once its work is done, and only while it holds what was read, so a crash or a write whose
// end was not learnt leaves it to be taken up again. That is safe. An add has its tenant's identity in the
// file, so it is the same tenant however often it is made; if that has ended since, the file has done its
// work. A change's file is given, synced before the write, the identity it is made to and what the fields it
// names held. It is made again only while they hold exactly that, so another's later write to them stands
// unless it put the old values back.
//
// What cannot be made is left where it is and logged WARN once for each take_up(), with the names of fields
// and never their values: a name in use, a name two tenants have, no such tenant, fields written by another
// since, or a file that is not an order. The files are untrusted input, bounded when read.
//
// What could not be done now is tried again by the one work-item policy (discipline 2), waited on the
// injected time and logged once when it begins. One file is in hand at a time (law 4), as loader work.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <functional>
#include <memory>

#include "aonbharr/names/tenant_writes.h"
#include "dannan/contract/time_source.h"
#include "dannan/sched/retry.h"
#include "dannan/sched/worker_pool.h"
#include "dannan/status/log.h"
#include "dannan/storage/file_system.h"

namespace aonbharr::names {

struct TenantFilesOptions {
  std::chrono::milliseconds deadline{10000};  // of each read of the space and each piece of disk work
  dannan::sched::RetryPolicy retry = dannan::sched::RetryPolicy::unbounded(std::chrono::seconds(1), std::chrono::seconds(60));
};

// Thread-safe; no call waits. `draw` gives a number from 0 up to 1, evenly: it spreads the retries, and is
// called by one thread at a time. Everything given by reference outlives it.
class TenantFiles {
 public:
  TenantFiles(TenantSpace& space, TenantWrites& writes, dannan::storage::FileSystem& files, dannan::storage::Path directory, dannan::sched::WorkerPool& workers,
              boost::asio::any_io_executor executor, const dannan::contract::TimeSource& time, const dannan::contract::WallClock& wall,
              std::function<double()> draw, dannan::status::ScopedLogger log, TenantFilesOptions options = {});
  ~TenantFiles();
  TenantFiles(const TenantFiles&) = delete;
  TenantFiles& operator=(const TenantFiles&) = delete;

  // Looks at the directory; asked while it is being looked at, looks once more after. Nothing once stopped.
  void take_up();

  // Idempotent. Nothing new starts after it returns; disk work and a write in hand end by themselves.
  void stop();

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::names
