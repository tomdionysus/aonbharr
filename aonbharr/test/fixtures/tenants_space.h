//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// How a test opens the tenants' space on a node that only writes records for the code under test to
// find: in the form the daemon asks for, as a space is refused in another, and without its majority,
// which is the writer's own wait and would keep a test from writing while a member is away.

#include "aonbharr/names/adopt.h"

namespace aonbharr::test {

inline dagda::heads::RegisterOptions peer_tenants_options() {
  auto out = names::tenants_options();
  out.majority = false;
  return out;
}

}  // namespace aonbharr::test
