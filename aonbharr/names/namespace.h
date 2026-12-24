//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The namespace: every tenant's paths, one register space in Dagda per tenant
// (`aonbharr.paths.<tenant id>`), the key a path in normal form and the value an entry. It opens the
// spaces of the tenants it is told of, reads and writes entries there, and keeps this node's count
// of each tenant's live paths, the bound `entries_max` is checked against. The design is the note
// TODO/2026-12-07-namespace-and-entries.md, "Spaces", "Reads, writes and bounds" and "The
// namespace component".
//
// It is control work (law 1): a lookup admits or refuses a request. Every call to the store is
// asynchronous with a deadline. The spaces' own work (opening, counting, following) runs on a strand
// over the executor given; at most `opening_max` spaces open at once (law 4), a burst of watch
// notices costs one catch-up, and a failure is retried by Dannan's one work-item policy on the
// injected time (discipline 2), the space still serving meanwhile if it was.
//
// Each operation's completion is posted to the executor its caller passed, never called inline,
// exactly once, stopped or not.
//
// Lifecycle: the composition root makes it once the store is open and stops it before the store
// stops. It never stops the context it is handed.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "aonbharr/names/entry.h"
#include "aonbharr/names/tenant_loader.h"
#include "dagda/context.h"
#include "dannan/contract/time_source.h"
#include "dannan/sched/retry.h"
#include "dannan/sched/walk.h"
#include "dannan/status/log.h"

namespace aonbharr::names {

// A tenant's space of paths, by its tenant id.
std::string paths_space(const std::string& tenant);

// The entry a register holds. Throws BadEntry when its value is not one, or when the objects the
// register names are not exactly the entry's: its content, then its gzip representation if it has
// one.
Entry entry_of(const dagda::heads::Register& value);

struct NamespaceOptions {
  std::chrono::milliseconds deadline{10000};  // each operation, and each call of a space's own work
  std::size_t page_operations = 256;          // keys visited per page
  std::size_t opening_max = 8;                // spaces opening or counting whole at once
  dannan::sched::RetryPolicy retry = dannan::sched::RetryPolicy::unbounded(std::chrono::seconds(1), std::chrono::seconds(300));
};

enum class SpacePhase : uint8_t {
  waiting,   // its turn to open has not come
  opening,   // opening, or reading its head
  counting,  // its paths are being counted whole
  serving,   // following the space
  retrying,  // a call failed; waiting to try again
};

// One tenant's space, for Status.
struct SpaceState {
  SpacePhase phase = SpacePhase::waiting;
  bool readable = false;     // lookups and listings are answered
  bool writable = false;     // puts are too: the count is known
  uint64_t entries = 0;      // live paths, as last counted here
  std::size_t failures = 0;  // in a row
  std::string why;           // the last failure

  bool operator==(const SpaceState&) const = default;
};

enum class LookupOutcome : uint8_t {
  found,        // `entry` serves the request
  redirect,     // nothing at the path, but its index exists beneath it: 301 to the path and a `/`
  absent,       // nothing there
  refused,      // a register is there, and it is not an entry: `why`
  unavailable,  // it could not be read here by the deadline: `why`
};

struct Lookup {
  LookupOutcome outcome = LookupOutcome::unavailable;
  std::string key;  // the key that answered
  std::optional<Entry> entry;
  dagda::heads::RegisterVersion version;  // the entry's
  std::string why;
};

enum class WriteOutcome : uint8_t {
  committed,    // `version` is what the path holds
  full,         // a new path past the tenant's entries_max; nothing was written
  unavailable,  // nothing was written: `why`
  unfinished,   // a majority of the agreed members did not take the commit, or not in time, and it may stand or yet land; or
                // the store refused it, as for an object it does not find, and writing that again may mend it: `why`
};

// What a put found at its path, and its commit was conditioned on: a version, a removed path's
// included, or none when nothing was ever written there.
struct PathBase {
  std::optional<dagda::heads::RegisterVersion> version;
  bool live = false;  // the path held a value
};

struct PathWrite {
  WriteOutcome outcome = WriteOutcome::unavailable;
  dagda::heads::RegisterVersion version;
  dagda::MutationEvidence evidence;  // the commit's, when one was begun
  bool replaced = false;             // of a put committed: the path held a value before it
  std::optional<PathBase> base;      // of a put whose path was read
  std::string why;
};

struct ListedPath {
  std::string path;
  std::optional<Entry> entry;  // none when the register is not an entry
  dagda::heads::RegisterVersion version;
  std::string why;  // why there is no entry
};

struct Listing {
  bool finished = false;
  dannan::sched::Page<ListedPath, std::string> page;  // `next` continues it unless complete()
  std::string why;
};

class Namespace {
 public:
  // Told on the namespace's strand of every followed tenant's space, by tenant id: once for each
  // follow(), though it changes nothing, and at each change of a space's state after it. Told of
  // nothing before the first follow(), nor once stop() has returned but what was already running.
  using Observer = std::function<void(const std::map<std::string, SpaceState>&)>;

  // `store`, `time` and the executor's context outlive the namespace. `observer` may be empty.
  Namespace(dagda::Context& store, boost::asio::any_io_executor executor, const dannan::contract::TimeSource& time, dannan::status::ScopedLogger log,
            NamespaceOptions options, Observer observer);
  // Stops it, if it was not.
  ~Namespace();
  Namespace(const Namespace&) = delete;
  Namespace& operator=(const Namespace&) = delete;

  // The tenants now in force: a new one's space is opened, and one no longer there is served no
  // more. Any thread; waits on nothing.
  void follow(std::shared_ptr<const Tenants> tenants);
  // Withdraws every watch and pending retry; every operation after it answers unavailable. Any
  // thread; waits on nothing.
  void stop();

  // What a GET or HEAD of `path`, in normal form, finds, by the index rule and then the
  // tenant's fallback (plan_read). Any thread; waits on nothing.
  void lookup(const std::string& tenant, const std::string& path, boost::asio::any_io_executor executor, std::function<void(Lookup)> done);
  // Writes `entry` at `path`, in normal form, naming its objects, which the caller keeps claimed
  // until this answers committed. Throws BadEntry for an entry that cannot be stored or whose ids
  // are not Dagda's. Any thread; waits on nothing.
  //
  // The commit is conditioned on what the path was read to hold. Another's write between the two is
  // read again, a bounded number of times, and then answered unavailable. `base` is for putting the
  // same entry again after an answer of unfinished, and is the one that answer gave: a path holding
  // this upload's own record is written with it again, as the first commit may stand on this node
  // alone, and anything else but the base is unavailable.
  void put(const std::string& tenant, const std::string& path, const Entry& entry, std::optional<PathBase> base, boost::asio::any_io_executor executor,
           std::function<void(PathWrite)> done);
  // Removes what `path` holds. Any thread; waits on nothing.
  void remove(const std::string& tenant, const std::string& path, boost::asio::any_io_executor executor, std::function<void(PathWrite)> done);
  // One page of the live paths under `prefix`, in key order, from a cursor a page before it gave.
  // Any thread; waits on nothing.
  void list(const std::string& tenant, const std::string& prefix, dannan::sched::Cursor<std::string> from, boost::asio::any_io_executor executor,
            std::function<void(Listing)> done);

  // Every followed tenant's space, by tenant id. Any thread; one lock, held to copy a pointer.
  std::map<std::string, SpaceState> states() const;

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::names
