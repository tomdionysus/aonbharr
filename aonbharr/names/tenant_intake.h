//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Writes the tenants that `aonbharrd add-tenant` left in the node's state (the namespace note, "The
// first tenants"): each file of the directory is one format 1 record named by its tenant's id, and
// becomes that tenant's register in `aonbharr.tenants`. The directory is looked at when take_up()
// says so, never polled.
//
// It creates and never replaces (the register's own condition decides, not a read before it). A
// tenant that has a record already keeps it, and the file stays, logged WARN, unless it says the
// same: then it is one whose removal failed, and it goes. A file goes only once its write has
// committed, so a crash or an unfinished write leaves it to be taken up again. What is not a record
// is untrusted input: it is bounded, left where it is and logged WARN by its name only.
//
// A failure is retried by the one work-item policy (discipline 2), waited on the injected time, and
// logged once when it begins. One file is in hand at a time (law 4).

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <memory>

#include "dagda/context.h"
#include "dannan/contract/time_source.h"
#include "dannan/sched/retry.h"
#include "dannan/sched/worker_pool.h"
#include "dannan/status/log.h"
#include "dannan/storage/file_system.h"

namespace aonbharr::names {

// The directory's name under the node's state.
inline constexpr const char* waiting_tenants_directory = "tenants.d";

struct TenantIntakeOptions {
  std::chrono::milliseconds deadline{10000};  // of each call on the store and each piece of disk work
  dannan::sched::RetryPolicy retry = dannan::sched::RetryPolicy::unbounded(std::chrono::seconds(1), std::chrono::seconds(60));
};

// Thread-safe; each call waits on nothing. `store`, `files`, `workers` and `time` outlive it.
class TenantIntake {
 public:
  TenantIntake(dagda::Context& store, dannan::storage::FileSystem& files, dannan::storage::Path directory, dannan::sched::WorkerPool& workers,
               boost::asio::any_io_executor executor, const dannan::contract::TimeSource& time, dannan::status::ScopedLogger log,
               TenantIntakeOptions options = {});
  ~TenantIntake();
  TenantIntake(const TenantIntake&) = delete;
  TenantIntake& operator=(const TenantIntake&) = delete;

  // Looks at the directory; asked while it is being looked at, looks once more after. Nothing once
  // stopped.
  void take_up();

  // Idempotent. Nothing new starts after it returns; disk work in hand ends on its worker.
  void stop();

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::names
