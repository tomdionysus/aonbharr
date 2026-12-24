//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The tenant loader: the tenants' register space in Dagda (`aonbharr.tenants`, one register per
// tenant id) loaded at one head and followed from there, published as one immutable snapshot of
// the records and the host table built from them. The design is the note
// TODO/2026-12-07-namespace-and-entries.md, "The tenant loader".
//
// It is control work (law 1): the records admit every request. It runs on a strand over the
// executor it is given, uses only Dagda's asynchronous calls, each with the deadline from its
// options, and never publishes a mix of two heads: a load pages on at the head its first page
// named, and a catch-up applies `changed()` to a copy published whole. A burst of watch notices
// costs one catch-up. A record that will not decode is refused, not fatal (discipline 3); a call
// that fails is retried by Dannan's one work-item policy, waited on the injected time
// (discipline 2); a catch-up that cannot be answered loads again from the start (discipline 1).
// The set is bounded by its bytes, `tenants_bytes`, an operator setting, and by no count of
// tenants (law 4, discipline 5; the capability principle).
//
// Lifecycle: the composition root starts it once the store is open and stops it before the store
// stops. It never stops the context it is handed.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "aonbharr/names/route.h"
#include "aonbharr/names/tenant.h"
#include "dagda/context.h"
#include "dannan/contract/time_source.h"
#include "dannan/identity/crypto.h"
#include "dannan/sched/retry.h"
#include "dannan/status/log.h"

namespace aonbharr::names {

inline constexpr const char* tenants_space = "aonbharr.tenants";

// A register in the tenants' space that names no tenant served: its key is not a tenant id, or its
// record will not decode.
struct RefusedTenant {
  std::string key;
  std::string why;

  bool operator==(const RefusedTenant&) const = default;
};

// A tenant that holds more than one record, written on the two sides of a split. It is served
// (standing_tenant()), and an administrator's change to it settles them.
struct UnsettledTenant {
  std::string id;
  std::size_t records = 0;

  bool operator==(const UnsettledTenant&) const = default;
};

// One load, whole: everything read at one head.
struct Tenants {
  dagda::heads::HeadIdentity at;          // generation 0: nothing was ever written
  std::map<std::string, Tenant> records;  // by tenant id
  HostTable hosts{std::map<std::string, Tenant>{}};
  std::vector<RefusedTenant> refused;                        // ascending by key
  std::map<std::string, dannan::identity::Hash256> digests;  // by tenant id: what names each entry (names/tenant_entry.h)
  std::vector<UnsettledTenant> unsettled;                    // ascending by id
};

struct TenantLoaderOptions {
  std::chrono::milliseconds deadline{10000};     // each call to the store
  std::size_t page_operations = 256;             // keys visited per page
  uint64_t tenants_bytes = uint64_t{256} << 20;  // keys and values held, refused ones included
  dannan::sched::RetryPolicy retry = dannan::sched::RetryPolicy::unbounded(std::chrono::seconds(1), std::chrono::seconds(300));
};

enum class LoaderPhase : uint8_t {
  stopped,     // not started, or stopped
  opening,     // opening the space and placing the watch
  loading,     // a whole load is in flight
  loaded,      // a snapshot is in force and following the space
  retrying,    // a call failed; waiting to try again, any earlier snapshot still in force
  over_bound,  // the records passed tenants_max; the earlier snapshot in force until they change
};

// The loader's state, for Status.
struct LoaderState {
  LoaderPhase phase = LoaderPhase::stopped;
  std::size_t failures = 0;  // in a row
  std::string why;           // the last failure, or what is over its bound

  bool operator==(const LoaderState&) const = default;
};

class TenantLoader {
 public:
  // Told on the loader's strand of each change of state and of each snapshot published; the
  // snapshot is the one in force, null before the first.
  using Observer = std::function<void(const LoaderState&, std::shared_ptr<const Tenants>)>;

  // `store`, `time` and `executor` outlive the loader.
  TenantLoader(dagda::Context& store, boost::asio::any_io_executor executor, const dannan::contract::TimeSource& time, dannan::status::ScopedLogger log,
               TenantLoaderOptions options, Observer observer);
  // Stops it, if it was not.
  ~TenantLoader();
  TenantLoader(const TenantLoader&) = delete;
  TenantLoader& operator=(const TenantLoader&) = delete;

  // Begins opening and loading. Once only; waits on nothing.
  void start();
  // Withdraws the watch and a pending retry; nothing more is done or told after it returns but
  // what was already running on the strand. Any thread; waits on nothing.
  void stop();

  // The snapshot in force, null before the first load. Any thread; one lock, held to copy a
  // pointer.
  std::shared_ptr<const Tenants> current() const;
  // Any thread; one lock.
  LoaderState state() const;

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::names
