//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Makes, changes and ends tenants in their merged space (names/tenant_fields.h), then settles the claims on
// their names and hosts (names/tenant_claiming.h). The admin API and the operator's files both come here.
//
// A tenant is judged by what this node holds and written at once, so a node that is cut off, or alone,
// makes and changes tenants: no other member is asked first, and nothing is left on disk to be made later.
// The answer says how many members hold the write of how many sought, and where each claim stands. A claim
// that waits or is lost never undoes the write.
//
// Only the fields that differ are written, so a change made meanwhile on another node to other fields is
// kept. On one node two writes of one tenant are not in hand together, or both could pass the same
// If-Held; the second is `busy`, never queued (law 4). Between nodes the later write of a field stands.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "aonbharr/names/tenant_claiming.h"
#include "aonbharr/names/tenant_fields.h"
#include "aonbharr/names/tenant_space.h"

namespace aonbharr::names {

struct TenantSaved {
  enum class Outcome : uint8_t {
    made,         // written, or it says already what was asked; an add: the tenant of that identity is here
    duplicate,    // add: a tenant here has the name, and is `tenant`; nothing written
    absent,       // there is no such tenant here, or it has ended, an add's own included; nothing written
    not_held,     // change, end: this node holds something other than the caller read; nothing written
    busy,         // another write of the tenant, or another add of the name, is in hand; nothing written
    refused,      // no record can carry it, or, but for an end, an entry of the tenant cannot be read; nothing written
    unavailable,  // the entries could not be read, or are still arriving; nothing written
    unknown,      // asked of the store, and not known to be written, or, where nothing differed, how many hold it
  };
  Outcome outcome = Outcome::unknown;
  TenantIdentity identity{};          // made, duplicate
  std::optional<NamedTenant> tenant;  // as it stands: made, duplicate; none once ended
  std::size_t held = 0;               // made: as EntriesWritten, or as EntriesHeld when nothing differed
  std::size_t sought = 0;
  std::vector<std::string> unseen;  // the members not known to hold it, for a log
  bool already = false;             // made: nothing differed, so nothing was written
  ClaimsSettled claims;             // made
  std::string why;                  // for a log; never a value
};

struct TenantWritesOptions {
  std::chrono::milliseconds deadline{10000};  // of each call on the space
};

// Thread-safe; no call waits, and `done` is posted to `executor` exactly once. `space` and `claiming`
// outlive it and every call it was given. It may go while a call is out.
class TenantWrites {
 public:
  // What a tenant is to be, by what it is: none when it is not the one the caller read (If-Held). It may
  // throw BadTenant, which is `refused`. Called once, by one thread at a time.
  using Change = std::function<std::optional<NamedTenant>(const NamedTenant& held)>;
  // Whether the tenant is the one the caller read, called as a Change is; told none for one that cannot be read
  // whole. Empty: it is ended whatever it is.
  using Guard = std::function<bool(const std::optional<NamedTenant>& held)>;

  TenantWrites(TenantSpace& space, TenantClaiming& claiming, boost::asio::any_io_executor executor, TenantWritesOptions options = {});

  // `identity` is drawn at random by the caller, who asks with the same one again when the end was not
  // learnt: what is written is then the same, and a tenant already there has its claims asked for again.
  void add(const TenantIdentity& identity, NamedTenant wanted, boost::asio::any_io_executor executor, std::function<void(TenantSaved)> done);
  void change(const TenantIdentity& identity, Change change, boost::asio::any_io_executor executor, std::function<void(TenantSaved)> done);
  // Ends one with an entry that cannot be read too, or it would stay for ever.
  void end(const TenantIdentity& identity, Guard guard, boost::asio::any_io_executor executor, std::function<void(TenantSaved)> done);

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::names
