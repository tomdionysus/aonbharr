//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Asks for the names a tenant wants and gives up those a change dropped (names/tenant_claims.h). Each
// claim is a decided key by itself, so one that is lost or cannot be decided holds up none of the others,
// and the tenant's change, already made, is never refused for it: a claim nobody could decide is waiting.
//
// ClaimKeys is the store of those keys. Dagda has no decided spaces yet, so it has a fake and no adapter,
// and nothing in the daemon uses this until it has.
//
// Taking a claim one already has, and giving up one that is no longer one's own, change nothing. So an
// answer that was lost needs no settling: the claim is waiting, and asking again tells.
//
// It is control work (law 1), done as it is asked and never queued (law 4): one reading, then one call for
// each claim, at most `at_once` of them out, each with its deadline. It never asks again by itself; the
// caller does, when the claims change or the cluster's reach does.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "aonbharr/names/tenant_claims.h"

namespace aonbharr::names {

struct ClaimsRead {
  bool answered = false;                       // else `why`
  std::map<std::string, TenantIdentity> held;  // the keys asked for that have a holder
  std::string why = {};                        // for a log
};

struct ClaimDecided {
  bool decided = false;                       // else it was refused or its end was not learnt: `why`
  std::optional<TenantIdentity> holder = {};  // who has it now, once decided
  std::string why = {};                       // for a log
};

// Thread-safe; no call waits. `done` is posted to `executor` exactly once, by `deadline`.
class ClaimKeys {
 public:
  virtual ~ClaimKeys() = default;
  // What this node knows decided, which may be behind.
  virtual void read(std::vector<std::string> keys, std::chrono::milliseconds deadline, boost::asio::any_io_executor executor,
                    std::function<void(ClaimsRead)> done) = 0;
  // Makes `identity` the holder if nobody is.
  virtual void take(std::string key, TenantIdentity identity, std::chrono::milliseconds deadline, boost::asio::any_io_executor executor,
                    std::function<void(ClaimDecided)> done) = 0;
  // Leaves the claim to nobody if `identity` is the holder.
  virtual void give_up(std::string key, TenantIdentity identity, std::chrono::milliseconds deadline, boost::asio::any_io_executor executor,
                       std::function<void(ClaimDecided)> done) = 0;
};

struct ClaimsSettled {
  std::map<std::string, ClaimState> states;  // by key, each the tenant wants
  std::vector<std::string> kept;             // dropped, and not known to be given up: to be asked again
  std::vector<std::string> why;              // for a log, one for each call that decided nothing
};

struct TenantClaimingOptions {
  std::chrono::milliseconds deadline{10000};  // of each call on the keys
  std::size_t at_once = 8;                    // calls out for one settling; at least 1
};

// Thread-safe; no call waits, and `done` is posted to `executor` exactly once. `keys` outlives it and
// every call it was given. It may go while a call is out.
class TenantClaiming {
 public:
  explicit TenantClaiming(ClaimKeys& keys, TenantClaimingOptions options = {});

  // `wanted` is nothing for a tenant that has ended; `dropped` holds the claims its change gives up, and is
  // the only leave there is to give one up. One that `wanted` names is kept.
  //
  // A renamed tenant keeps its old name until the new one is confirmed (the cluster design, 3.7), so a
  // rename that loses leaves it the name it had. An old name in `asked_for`, the claims other tenants want,
  // is let go at once: two tenants that swap names would else wait on each other for ever.
  void settle(const TenantIdentity& identity, const std::optional<NamedTenant>& wanted, const std::vector<std::string>& dropped,
              const std::set<std::string>& asked_for, boost::asio::any_io_executor executor, std::function<void(ClaimsSettled)> done);

 private:
  ClaimKeys& _keys;
  TenantClaimingOptions _options;
};

}  // namespace aonbharr::names
