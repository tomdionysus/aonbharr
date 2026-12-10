//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What the states of the tenants' spaces say of this node's health, as its readiness check
// `aonbharr.paths`: the note TODO/2026-12-07-namespace-and-entries.md, "Operating". Until every
// tenant followed has been readable here at once the node is not ready. From then on a tenant that
// cannot be read makes it degraded and no worse: every node opens a new tenant at the same moment,
// and not ready on every node would take them all out of DNS for every other tenant.
//
// Pure, with no port: told the states by the namespace's observer, whose strand is all that
// touches it. Not thread-safe; it waits on nothing.

#include <map>
#include <string>

#include "aonbharr/names/namespace.h"
#include "dannan/status/readiness.h"

namespace aonbharr::names {

struct PathsVerdict {
  dannan::status::Health health = dannan::status::Health::not_ready;
  std::string reason;  // how many cannot be read, and the first of them; empty when ready

  bool operator==(const PathsVerdict&) const = default;
};

class PathsHealth {
 public:
  PathsVerdict judge(const std::map<std::string, SpaceState>& states);

 private:
  bool _was_ready = false;
};

}  // namespace aonbharr::names
