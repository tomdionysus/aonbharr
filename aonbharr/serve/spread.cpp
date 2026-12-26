//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/spread.h"

#include <string>

namespace aonbharr::serve {

void tell_spread(const Spread& spread, dannan::http::Headers& headers, dannan::json::object& body) {
  if (!spread.is_short()) return;
  headers.set("Tir-Spread", "held=" + std::to_string(spread.held) + ", sought=" + std::to_string(spread.sought));
  body["spread"] = dannan::json::object{{"held", spread.held}, {"sought", spread.sought}};
}

}  // namespace aonbharr::serve
