//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Keeps the claims on names and hosts as the tenants ask (names/tenant_claiming.h), whichever node made the
// change: it settles all of them after the tenants, the claims or the members within reach have changed. So a
// claim that waited for a majority is asked for when there is one, and what a node began and did not live to
// end is finished by the others.
//
// It is woken, never polls. Every node is woken by the same change, so each waits a while of its own first:
// the node that made the change is then done with it, and the first of the others leaves the rest nothing to
// do. What wakes it in that time is one pass more, not many (law 4); one pass is in hand at a time.
//
// A pass that left something undone is made again by the one work-item policy (discipline 2), waited on the
// injected time, and logged WARN once when that begins. A wake brings it forward, as what changed may be what
// it lacked; the policy goes on from where it was until a pass leaves nothing.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <functional>
#include <memory>

#include "aonbharr/names/tenant_claiming.h"
#include "dannan/contract/time_source.h"
#include "dannan/sched/retry.h"
#include "dannan/status/log.h"

namespace aonbharr::names {

struct ClaimKeeperOptions {
  std::chrono::milliseconds spread{2000};  // from a wake to its pass, at most; at the least half of it
  dannan::sched::RetryPolicy retry = dannan::sched::RetryPolicy::unbounded(std::chrono::seconds(5), std::chrono::seconds(300));
};

// Thread-safe; no call waits. `draw` gives a number from 0 up to 1, evenly, and is called by one thread at a
// time. Everything given by reference outlives it.
class ClaimKeeper {
 public:
  ClaimKeeper(TenantClaiming& claiming, boost::asio::any_io_executor executor, const dannan::contract::TimeSource& time, std::function<double()> draw,
              dannan::status::ScopedLogger log, ClaimKeeperOptions options = {});
  ~ClaimKeeper();
  ClaimKeeper(const ClaimKeeper&) = delete;
  ClaimKeeper& operator=(const ClaimKeeper&) = delete;

  // Something changed, or the daemon has started. Nothing once stopped.
  void wake();

  // Idempotent. No pass starts after it returns; one in hand ends by itself.
  void stop();

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::names
