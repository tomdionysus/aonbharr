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
// a majority of the members holds it, and one that fell short stands where it landed, so a member may
// hold one that others have not. The lease puts two nodes' writes
// in order and no more. After the write every member is asked
// again, and only when all hold the new record is the tenant said to be added or changed; until then
// that is not known, the log names who did not say, and the file stays.
//
// A record creates and never replaces. An id that has a record keeps it, a retired tenant's emptied one
// included, so an id is never used again: the file stays, logged WARN, unless it says the same; then
// its write or its removal was cut short, and it goes.
//
// A change writes the whole record back, so one made to an older record would undo another's and could
// bring back a key withdrawn since. The digest of what was read (names/tenant_entry.h) goes into the
// change's file, synced, and the record is written on condition that this is there still. A change
// found begun is made again only to what it was begun on; if another has written the tenant by then and
// it does not hold the change, the file is left, logged WARN with the names of the fields that differ.
// So is one for a tenant that is not there, or with a result no record can carry. A round that ends
// gives the lease back, one left by a crash included.
//
// A tenant written on both sides of a split holds a record of each. A change to it is made to what is
// served meanwhile (standing_tenant()) and replaces every record read, which settles them; one that
// asks for just what is served does so too. No change makes a retired tenant live again, and none
// settles live records into one that would read as retired (why_not_written()).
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
//
// The admin API asks for a write by request() (TODO/2026-12-14-admin-api.md, "The tenant writes,
// decided"): the request is a file like the operator's, and its answer follows the file. Before it is
// left the members are asked, and what they hold decides at once, with nothing written: an id that has
// a record, a change to no tenant, or to a record other than the caller read (If-Match). A change is
// written whole (names/tenant_change.h, whole_settings) on what was read, so a later one is never
// undone. The file's removal answers made; a file left as one that cannot be made is removed and
// answered so; one not made by the deadline is answered unknown and stays, to be made later. One write
// waits for a tenant at a time: another, or a file an operator left for it, answers busy, never queued
// (law 4). Nothing waits on the caller; its answer is posted to its executor.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <functional>
#include <memory>
#include <string>

#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_witness.h"
#include "dagda/context.h"
#include "dannan/context.h"
#include "dannan/contract/time_source.h"
#include "dannan/identity/crypto.h"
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
  std::chrono::milliseconds request_deadline{30000};  // of a request's write, from its file being left: `admin.write_deadline`
};

// A write the admin API asks for.
struct TenantWrite {
  enum class Kind : uint8_t { add, change };
  Kind kind = Kind::add;
  std::string tenant;
  Tenant record;  // add: the record; change: the settings wanted, whole, its keys not read
  // change: whether what the members hold, by its digest, is what the caller read (If-Match); unset for any.
  std::function<bool(const dannan::identity::Hash256&)> matches;
};

// What became of it.
struct TenantWritten {
  enum class Outcome : uint8_t {
    made,         // the members hold `record`
    duplicate,    // add: the id has a record, in use or retired; nothing written
    absent,       // change: there is no such tenant; nothing written
    changed,      // change: the record held is not the one read; its file, if left, is removed
    busy,         // another write for the tenant waits; nothing written
    refused,      // no record can carry it, or the tenant may not become it; nothing written, or its file removed
    unavailable,  // not every member answered and agreed; nothing written
    unknown,      // written, and not confirmed by the deadline, or the intake stopped: the file stays
  };
  Outcome outcome = Outcome::unknown;
  std::string why;                   // for a log; never a value
  dannan::net::Bytes record;         // made: what the members hold
  dannan::identity::Hash256 digest;  // made: its name, as digest_of() gives it
};

const char* outcome_name(TenantWritten::Outcome outcome);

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

  // Asks for a write; `completion` is posted to `executor` once with its outcome. Once stopped, or at
  // stop(), it is unavailable or unknown.
  void request(TenantWrite asked, boost::asio::any_io_executor executor, std::function<void(TenantWritten)> completion);

  // Idempotent. Nothing new starts after it returns; disk work in hand ends on its worker.
  void stop();

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::names
