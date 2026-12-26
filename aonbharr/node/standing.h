//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What this node's standing in the cluster (the cluster design, 4.3) means for the files it serves: the
// check `aonbharr.cluster` of its readiness, whose reason the operator reads on the operations listener
// and at /api/v1/node. A node that holds nothing and belongs to nothing is not ready and says it is
// waiting; one that holds files goes on serving them whatever its standing, and says what is wrong. Only
// a retired one is not ready though it holds some: its copies are no longer kept.
//
// The states are Dannan's `cluster::NodeState`, one flag each, and several hold together. Nothing gives
// them to the daemon until Dannan's contract 2 works.

#include <string>

#include "dannan/status/readiness.h"

namespace aonbharr::node {

inline constexpr const char* standing_check = "aonbharr.cluster";

struct Standing {
  bool not_founded = false;
  bool unfounded = false;  // identity and data of an older version, and no founded record
  bool joining = false;
  bool member = false;
  bool cut_off = false;
  bool stores_lost = false;
  bool store_unavailable = false;
  bool restored = false;
  bool leaving = false;
  bool retired = false;
  bool former = false;
  bool stranger = false;

  bool operator==(const Standing&) const = default;
};

struct Judged {
  dannan::status::Health health = dannan::status::Health::not_ready;
  std::string why;  // empty when ready
};

// The worst that holds; of several as bad, each is named. Ready only for a member and nothing else.
Judged judge(const Standing& standing);

}  // namespace aonbharr::node
