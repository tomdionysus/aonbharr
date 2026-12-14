//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Writes the tenants that `aonbharrd add-tenant` left in the node's state (the namespace note, "The
// first tenants"), and makes the changes `aonbharrd set-tenant` left ("A single-page app"). A file
// named by a tenant's id is its record, and becomes its register in `aonbharr.tenants`; `<id>.change`
// is a change to the record there (names/tenant_change.h). The directory is looked at when take_up()
// says so, never polled, and a tenant is added before it is changed.
//
// Both are made under the one lease for changes and only when every member of the agreed roster
// answers, is caught up and holds the same record (names/tenant_witness.h): a write is finished once
// its writer alone holds it, so any member may hold one no other has. The lease puts two nodes' writes
// in order and no more. After the write every member is asked
// again, and only when all hold the new record is the tenant said to be added or changed; until then
// that is not known, the log names who did not say, and the file stays.
//
// A record creates and never replaces. An id that has a record keeps it, a retired tenant's emptied one
// included, so an id is never used again: the file stays, logged WARN, unless it says the same; then
// its write or its removal was cut short, and it goes.
//
// A change writes the whole record back, so one made to an older record would undo another's and could
// bring back a key withdrawn since. The version read goes into the change's file, synced, and the
// record is written on condition that it is there still. A change found begun is made again only to the
// version it was begun on; if the record is another's by then and does not hold it, the file is left,
// logged WARN with the names of the fields that differ. So is one for a tenant that is not there, or
// with a result no record can carry. A round that ends gives the lease back, one left by a crash included.
//
// What remains: a holder not heard for ten minutes loses the lease, and the condition on the write is
// its own node's view only, so one that stood still that long between its read and its write, and
// writes before its node has heard of a change made meanwhile, undoes that change. Change one tenant
// at a time.
//
// A file goes only once every member holds its write, so a crash or an unfinished write leaves it to be
// taken up again, and only while it holds what was written, so a later one is never removed unread.
// What is neither a record nor a change is untrusted input: it is bounded, left where it is and
// logged WARN by its name only. The log names the fields changed, never their values, and how long
// the change had waited: one left on a node that was down may land over newer settings.
//
// A failure is retried by the one work-item policy (discipline 2), waited on the injected time, and
// logged once when it begins. One file is in hand at a time (law 4).

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <functional>
#include <memory>

#include "aonbharr/names/tenant_witness.h"
#include "dagda/context.h"
#include "dannan/context.h"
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

// Thread-safe; each call waits on nothing. `draw` gives a number from 0 up to 1, evenly: it spreads the
// retries, and is called by one thread at a time. `store`, `nodes`, `witness`, `files`, `workers`, `time` and `wall` outlive it.
class TenantIntake {
 public:
  TenantIntake(dagda::Context& store, const dannan::Nodes& nodes, TenantWitness& witness, dannan::storage::FileSystem& files, dannan::storage::Path directory,
               dannan::sched::WorkerPool& workers, boost::asio::any_io_executor executor, const dannan::contract::TimeSource& time,
               const dannan::contract::WallClock& wall, std::function<double()> draw, dannan::status::ScopedLogger log, TenantIntakeOptions options = {});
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
