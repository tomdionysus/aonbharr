//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Asks for the names tenants want and gives up those they no longer do (names/claim_record.h has the rule).
// Each claim is a decided key by itself, so one that is lost or cannot be decided holds up none of the others,
// and the tenant's change, already made, is never refused for it: a claim nobody could decide is waiting.
//
// Everything is worked out from the claims and the entries this node reads, never from who made a change, so
// any node finishes what another began and did not live to end. Each call is a compare with the claim that was
// read: one that another node has decided since is left as it is. So an answer that was lost needs no settling
// either; asking again tells.
//
// ClaimKeys is the store of the claims. Dagda has no decided spaces yet, so it has a fake and no adapter, and
// nothing in the daemon uses this until it has.
//
// It is control work (law 1), done as it is asked and never queued (law 4): the readings, then rounds of one
// call for each claim due, at most `at_once` of them out, each with its deadline and none made twice. A round
// follows another only when that one changed what is due. It never asks again by itself; the caller does, when
// the tenants, the claims or the cluster's reach change.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "aonbharr/names/claim_record.h"
#include "aonbharr/names/tenant_claims.h"
#include "aonbharr/names/tenant_space.h"

namespace aonbharr::names {

struct ClaimsRead {
  bool answered = false;                    // else `why`
  std::map<std::string, ClaimRecord> held;  // every claim that has a holder
  std::string why = {};                     // for a log
};

struct ClaimDecided {
  bool decided = false;                 // else it was refused or its end was not learnt: `why`
  std::optional<ClaimRecord> now = {};  // what the claim says, once decided; none when nobody has it
  std::string why = {};                 // for a log
};

// Thread-safe; no call waits. `done` is posted to `executor` exactly once, by `deadline`.
class ClaimKeys {
 public:
  virtual ~ClaimKeys() = default;
  // What this node knows decided, which may be behind.
  virtual void read(std::chrono::milliseconds deadline, boost::asio::any_io_executor executor, std::function<void(ClaimsRead)> done) = 0;
  // Makes the claim `wanted` if it is `was`, none being nobody's.
  virtual void decide(std::string key, std::optional<ClaimRecord> was, std::optional<ClaimRecord> wanted, std::chrono::milliseconds deadline,
                      boost::asio::any_io_executor executor, std::function<void(ClaimDecided)> done) = 0;
};

struct ClaimsSettled {
  // Of the tenant asked for, by key, each it wants; none when the tenants could not be read. One it has by an
  // entry since written over is waiting until it is claimed again, and its host is served all the same.
  std::map<std::string, ClaimState> states;
  std::vector<std::string> kept;  // its own and no longer wanted: not yet to be given up, or not known to be
  bool again = false;             // something was not read or not decided, and is to be asked again
  std::vector<std::string> why;   // for a log, one for each
};

// The tenants this node holds and where the claims of each stand, as read and nothing asked for.
struct TenantsStanding {
  bool answered = false;  // else the tenants could not be read: `why`
  TenantsHeld here;
  // Of each tenant here, by key, each it wants, as ClaimsSettled::states says them. All wait when the claims
  // could not be read.
  std::map<TenantIdentity, std::map<std::string, ClaimState>> states;
  std::vector<std::string> why;  // for a log, one for each thing not read
};

struct TenantClaimingOptions {
  std::chrono::milliseconds deadline{10000};  // of each call on the space and the keys
  std::size_t at_once = 8;                    // claims in hand for one settling; at least 1
};

// Thread-safe; no call waits, and `done` is posted to `executor` exactly once. `space` and `keys` outlive it
// and every call it was given. It may go while a call is out.
class TenantClaiming {
 public:
  TenantClaiming(TenantSpace& space, ClaimKeys& keys, TenantClaimingOptions options = {});

  // The claims of one tenant, as after its change.
  void settle(const TenantIdentity& identity, boost::asio::any_io_executor executor, std::function<void(ClaimsSettled)> done);
  // Those of every tenant; `states` and `kept` stay empty.
  void settle_all(boost::asio::any_io_executor executor, std::function<void(ClaimsSettled)> done);
  // Decides nothing. `only`: the claims of that tenant alone; none: of all.
  void look(std::optional<TenantIdentity> only, boost::asio::any_io_executor executor, std::function<void(TenantsStanding)> done);

 private:
  TenantSpace& _space;
  ClaimKeys& _keys;
  TenantClaimingOptions _options;
};

}  // namespace aonbharr::names
