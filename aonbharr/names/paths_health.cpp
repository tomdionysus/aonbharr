//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/paths_health.h"

#include <cstddef>

namespace aonbharr::names {

PathsVerdict PathsHealth::judge(const std::map<std::string, SpaceState>& states) {
  using dannan::status::Health;
  std::size_t unreadable = 0;
  std::string first;
  for (const auto& [tenant, state] : states) {
    if (state.readable) continue;
    if (++unreadable == 1) first = tenant + (state.why.empty() ? " is not open yet" : ": " + state.why);
  }
  if (unreadable == 0) {
    _was_ready = true;
    return {Health::ready, {}};
  }
  return {_was_ready ? Health::degraded : Health::not_ready,
          std::to_string(unreadable) + " of " + std::to_string(states.size()) + " tenants cannot be read here, first " + first};
}

}  // namespace aonbharr::names
