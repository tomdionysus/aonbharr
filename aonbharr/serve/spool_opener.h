//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Empties the spool once the node has started, and again after a failure until it succeeds, so that
// a disk put right is taken back without a restart: until then the spool admits nothing and the node
// serves files only (the note TODO/2026-12-07-namespace-and-entries.md, "Operating"). The observer is
// told each attempt's end, from which the composition root sets the check `aonbharr.uploads`.
//
// A failed attempt waits by the one work-item policy on the injected time (discipline 2), one attempt
// outstanding at a time; it never gives up, as nothing else would try again.
//
// Lifecycle: made and started by the composition root after the spool, and stopped before the spool
// goes.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <functional>
#include <memory>

#include "aonbharr/serve/spool.h"
#include "dannan/contract/time_source.h"
#include "dannan/sched/retry.h"
#include "dannan/status/log.h"

namespace aonbharr::serve {

class SpoolOpener {
 public:
  // Told on the opener's strand of each attempt; after one that ended `done`, of no more. Told of
  // nothing once stop() has returned but what was already running.
  using Observer = std::function<void(const Spool::Emptied&)>;

  // `spool`, `time` and the executor's context outlive this one's stop().
  SpoolOpener(Spool& spool, boost::asio::any_io_executor executor, const dannan::contract::TimeSource& time, dannan::status::ScopedLogger log,
              Observer observer, dannan::sched::RetryPolicy retry = dannan::sched::RetryPolicy::unbounded(std::chrono::seconds(1), std::chrono::seconds(60)));
  // Stops it, if it was not.
  ~SpoolOpener();
  SpoolOpener(const SpoolOpener&) = delete;
  SpoolOpener& operator=(const SpoolOpener&) = delete;

  // The first attempt. Once; a second throws std::logic_error. Any thread; waits on nothing.
  void start();
  // Begins no more attempts. Any thread; waits on nothing.
  void stop();

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::serve
