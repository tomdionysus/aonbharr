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

// What Aonbharr's register spaces are opened with. A commit finishes only once a majority of the
// agreed members hold it, so what a client or an operator is told was written outlives this node. The
// head does not record that: it binds the commits of the node that opened with it, so every open
// takes these. What becomes of two writes to one key on the two sides of a split is recorded, and is
// asked for by name.

// A tenant's paths: the later write is the path's.
inline dagda::heads::RegisterOptions paths_options() {
  auto out = dagda::Context::Registers::defaults();
  out.majority = true;
  out.form.concurrent = dagda::heads::ConcurrentRule::later_write_wins;
  return out;
}

// The tenants: both records are kept until an administrator settles them (names/tenant_entry.h).
inline dagda::heads::RegisterOptions tenants_options() {
  auto out = dagda::Context::Registers::defaults();
  out.majority = true;
  out.form.concurrent = dagda::heads::ConcurrentRule::keep_both;
  return out;
}

// Any thread; waits on nothing. `executor` is never posted to once this has returned false.
inline bool is_open_here(dagda::Context& store, const dagda::heads::SpaceId& space, const boost::asio::any_io_executor& executor) {
  const auto placed = store.heads().watch(space, executor, [](const dagda::heads::HeadMoved&) {});
  if (placed.watching) store.heads().unwatch(space, placed.token);
  return placed.watching;
}

}  // namespace aonbharr::names
