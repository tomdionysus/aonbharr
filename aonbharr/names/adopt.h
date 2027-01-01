//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Opening a head space on this node: with what options, and whether it is open. Dagda opens a space
// once on a node, closes none, and refuses a second open; an open that outlived its deadline may
// still have landed. So a refused open does not say that the space is shut. A watch does: Dagda
// places one only on a space open here.

#include <boost/asio/any_io_executor.hpp>

#include "dagda/context.h"

namespace aonbharr::names {

// What every register space of Aonbharr's is opened with. A commit finishes only once a majority of
// the members hold it, so what a client or an operator is told was written outlives this node. The
// head does not record it: it binds the commits of the node that opened with it, so every open
// takes these.
inline dagda::heads::RegisterOptions register_options() {
  auto out = dagda::Context::Registers::defaults();
  out.majority = true;
  return out;
}

// Any thread; waits on nothing. `executor` is never posted to once this has returned false.
inline bool is_open_here(dagda::Context& store, const dagda::heads::SpaceId& space, const boost::asio::any_io_executor& executor) {
  const auto placed = store.heads().watch(space, executor, [](const dagda::heads::HeadMoved&) {});
  if (placed.watching) store.heads().unwatch(space, placed.token);
  return placed.watching;
}

}  // namespace aonbharr::names
