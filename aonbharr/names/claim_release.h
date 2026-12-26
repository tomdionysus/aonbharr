//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The operator's act for a claim that no node can settle: the write that asked for the name was lost with its
// node after the claim was decided, so no copy will ever show that it was seen, and TenantClaiming, for which
// a version not seen proves nothing, keeps the name for ever (the cluster design, 3.7; TODO/ACTIVE.md, "Claims
// on names given up").
//
// This node can say only that its own copy has not seen the asking, never that no copy has: the operator is the
// one who knows a node is gone for good. So it lists what may be such a claim and frees the one it is told to.
// Freeing one wrongly loses no tenant and no change: when the asking arrives after all the tenant claims the
// name again, and has it unless another was given it meanwhile.
//
// It is control work (law 1): the readings, then one compare with the claim as it was read, each call with its
// deadline and none made twice.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "aonbharr/names/claim_record.h"
#include "aonbharr/names/tenant_claiming.h"
#include "aonbharr/names/tenant_space.h"

namespace aonbharr::names {

struct ClaimsUnseen {
  bool answered = false;                 // else `why`
  std::vector<ClaimsDue::Claim> claims;  // by key, and who holds each
  std::string why = {};                  // for the operator
};

struct ClaimReleased {
  enum class Outcome : uint8_t {
    released,
    not_held,   // by the tenant named: nobody has it, or another does
    not_lost,   // its tenant asks for it here, or its asking was seen here and it is settled without an operator
    not_known,  // it could not be read, or its end was not learnt; asking again tells
  };
  Outcome outcome = Outcome::not_known;
  std::string why = {};  // for the operator
};

// Thread-safe; no call waits, and `done` is posted to `executor` exactly once. `space` and `keys` outlive it
// and every call it was given. It may go while a call is out.
class ClaimRelease {
 public:
  ClaimRelease(TenantSpace& space, ClaimKeys& keys, std::chrono::milliseconds deadline);  // of each call on them

  void list(boost::asio::any_io_executor executor, std::function<void(ClaimsUnseen)> done);
  void release(std::string key, const TenantIdentity& holder, boost::asio::any_io_executor executor, std::function<void(ClaimReleased)> done);

 private:
  TenantSpace& _space;
  ClaimKeys& _keys;
  std::chrono::milliseconds _deadline;
};

}  // namespace aonbharr::names
