//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/node/standing.h"

namespace aonbharr::node {

using dannan::status::Health;

Judged judge(const Standing& standing) {
  std::string stops;
  std::string hinders;
  const auto say = [](std::string& to, bool holds, const char* text) {
    if (holds) to += (to.empty() ? "" : "; ") + std::string(text);
  };
  say(stops, standing.not_founded || standing.stranger, "waiting, not founded: found the cluster on one node, or join this node to it");
  say(stops, standing.joining, "joining the cluster");
  say(stops, standing.retired, "retired from the cluster");
  say(hinders, standing.unfounded, "waiting, not founded: serving what an older version left here until the cluster is founded over it");
  say(hinders, standing.former, "a member of a founding that was replaced: join the new one");
  say(hinders, standing.cut_off, "cut off from most of the cluster: what needs a majority is refused");
  say(hinders, standing.stores_lost, "a store of this node's is lost");
  say(hinders, standing.store_unavailable, "a store of this node's cannot be read");
  say(hinders, standing.restored, "put back from a copy, and not yet taken back by the others");
  say(hinders, standing.leaving, "leaving the cluster");
  if (!stops.empty()) return {Health::not_ready, stops};
  if (!hinders.empty()) return {Health::degraded, hinders};
  if (!standing.member) return {Health::not_ready, "its standing in the cluster is not known"};
  return {Health::ready, {}};
}

}  // namespace aonbharr::node
