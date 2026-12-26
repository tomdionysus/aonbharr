//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// How far a write has spread, as every API of ours answers it (the stack's web standard, "Changes"): one short
// of its spread has succeeded, and says so in a header and in the body. One that reached it says nothing of it.

#include <cstddef>

#include "dannan/http/server.h"
#include "dannan/json/json.h"

namespace aonbharr::serve {

struct Spread {
  std::size_t held = 0;    // the members known to hold it
  std::size_t sought = 0;  // those it is meant for
  bool is_short() const { return held < sought; }
};

void tell_spread(const Spread& spread, dannan::http::Headers& headers, dannan::json::object& body);

}  // namespace aonbharr::serve
