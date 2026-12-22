//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The operator's word that a dead member has gone, for now (Tom, 2026-12-22): Dannan's stand_down,
// which keeps the member in the agreed roster and takes its vote, so that a tenant's add or change
// asks it no more (names/tenant_witness.h). Each node keeps its own agreed roster, so the word is
// given on every live member; until all have given it they ask different sets, and a change is
// refused naming those that have not. A member that comes back votes again, and is asked again.
//
// Only the running daemon holds the roster, and `aonbharrd stand-down` runs beside it, so the command
// leaves the word in a directory of the node's state, one empty file named by the member's id, and the
// daemon takes it up when it is started or reloaded. A word refused is not kept: a member heard within
// dead_after is up, and leaves by draining; done later of its own accord, the word would surprise.

#include <functional>
#include <string>
#include <vector>

#include "dannan/identity/node_id.h"
#include "dannan/membership/agreed_roster.h"
#include "dannan/status/log.h"
#include "dannan/storage/file_system.h"

namespace aonbharr::node {

// Under the node's state directory.
inline constexpr const char* waiting_stand_downs_directory = "stand-down.d";

// Leaves the word that `member` has gone in `directory`, made 0700 if absent, and returns its path;
// left twice, it is one word. Waits on the disk. Throws std::runtime_error when the disk fails.
dannan::storage::Path leave_stand_down(const dannan::identity::NodeId& member, const dannan::storage::Path& directory, dannan::storage::FileSystem& files);

// Stands down each member left in `directory` with `stand_down` (Dannan's Nodes::stand_down: it waits
// on the state device, throws std::invalid_argument for this node), logs what came of each, and returns
// those lines in the order taken. A word's file goes once it is done or refused, and stays when
// `stand_down` throws anything else. A file that names no node is left alone. Waits on the disk and on
// the state device: run it on a worker.
std::vector<std::string> take_up_stand_downs(const dannan::storage::Path& directory, dannan::storage::FileSystem& files,
                                             const std::function<dannan::membership::StandDown(const dannan::identity::NodeId&)>& stand_down,
                                             const dannan::status::ScopedLogger& log);

}  // namespace aonbharr::node
