//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A worker pool's schedule on a simulated world: each task is an event of the world's time, and what
// comes back takes the event out. The cancel is never empty, may be called from any thread, twice and
// after the task ran; once called the task never runs and what it held is let go. The world outlives
// both.

#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <utility>

#include "dannan/test/fixtures/sim/world.h"

namespace aonbharr::test {

inline auto on_world(dannan::test::sim::World& world) {
  return [&world](std::chrono::milliseconds after, std::function<void()> task) -> std::function<void()> {
    const auto event = world.schedule(static_cast<uint64_t>(after.count()), std::move(task));
    return [&world, event] { world.cancel(event); };
  };
}

}  // namespace aonbharr::test
