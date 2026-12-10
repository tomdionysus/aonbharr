//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Whether a head space is open on this node. Dagda opens a space once on a node, closes none, and
// refuses a second open; an open that outlived its deadline may still have landed. So a refused open
// does not say that the space is shut. A watch does: Dagda places one only on a space open here.

#include <boost/asio/any_io_executor.hpp>

#include "dagda/context.h"

namespace aonbharr::names {

// Any thread; waits on nothing. `executor` is never posted to once this has returned false.
inline bool is_open_here(dagda::Context& store, const dagda::heads::SpaceId& space, const boost::asio::any_io_executor& executor) {
  const auto placed = store.heads().watch(space, executor, [](const dagda::heads::HeadMoved&) {});
  if (placed.watching) store.heads().unwatch(space, placed.token);
  return placed.watching;
}

}  // namespace aonbharr::names
