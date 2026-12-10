//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// TODO/2026-12-07-namespace-and-entries.md, "Operating" (`aonbharr.uploads`) and "The spool": the spool
// takes nothing until it is emptied, and a disk put right is taken back without a restart, tried again
// by the one work-item policy on the injected time (discipline 2).

#include <gtest/gtest.h>

#include <chrono>
#include <functional>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/serve/spool_opener.h"
#include "dannan/sched/class_gate.h"
#include "dannan/sched/worker_pool.h"
#include "dannan/test/fixtures/recording_sink.h"
#include "dannan/test/fixtures/sim/disk.h"
#include "dannan/test/fixtures/sim/world.h"
#include "dannan/test/fixtures/stepped_time.h"

namespace aonbharr::serve {
namespace {

namespace sim = dannan::test::sim;
const dannan::storage::Path directory = "/var/spool/aonbharr";

class ServeSpoolOpener : public ::testing::Test {
 protected:
  ServeSpoolOpener() {
    dannan::sched::WorkerPoolConfig config;
    config.threads = 3;
    config.schedule = [this](std::chrono::milliseconds after, std::function<void()> task) {
      world.after(static_cast<uint64_t>(after.count()), std::move(task));
    };
    pool = std::make_unique<dannan::sched::WorkerPool>(config, gates, nullptr, &time, [] { return 0.0; });
    pool->start();
    SpoolOptions bounds;
    bounds.directory = directory;
    bounds.max_bytes = bounds.principal_max_bytes = 1 << 20;
    spool = std::make_unique<Spool>(disk, *pool, time, dannan::status::ScopedLogger(log, "aonbharr.spool"), bounds);
    opener = std::make_unique<SpoolOpener>(*spool, world.io.get_executor(), clock, dannan::status::ScopedLogger(log, "aonbharr.uploads"),
                                           [this](const Spool::Emptied& got) { told.push_back(got); });
  }
  ~ServeSpoolOpener() override {
    opener->stop();
    pool->stop();
  }

  // A name the spool does not make: the directory is not its own, so emptying it is refused.
  void spoil() {
    ASSERT_TRUE(disk.make_directories(directory).ok());
    ASSERT_TRUE(disk.open(directory / "someone's", dannan::storage::OpenMode::creating()).ok());
  }
  bool told_of(size_t attempts) {
    return world.run_until([&] { return told.size() >= attempts; }, 60000);
  }
  // Runs all that is left to run, the opener's clock standing still.
  void settle() {
    world.run_until([] { return false; }, 60000);
  }

  sim::World world{7};
  sim::Time time{world};
  sim::Disk disk{world.random};
  dannan::test::SteppedTime clock;  // the opener's, moved by hand
  std::shared_ptr<dannan::test::RecordingSink> log = std::make_shared<dannan::test::RecordingSink>();
  dannan::sched::ClassGates gates{{}, {}, &time, [] { return 0.0; }};
  std::unique_ptr<dannan::sched::WorkerPool> pool;
  std::unique_ptr<Spool> spool;
  std::vector<Spool::Emptied> told;
  std::unique_ptr<SpoolOpener> opener;
};

TEST_F(ServeSpoolOpener, OpensTheSpoolAndSaysSoOnce) {
  EXPECT_EQ(spool->admit("ann", 10).why, Spool::Refused::not_ready);
  opener->start();
  ASSERT_TRUE(told_of(1));
  EXPECT_EQ(told.front().end, SpoolEnd::done) << told.front().why;
  EXPECT_NE(spool->admit("ann", 10).body, nullptr);
  clock.advance(std::chrono::minutes(2));
  settle();
  EXPECT_EQ(told.size(), 1u);
}

TEST_F(ServeSpoolOpener, TriesAgainUntilTheDirectoryIsPutRight) {
  spoil();
  opener->start();
  ASSERT_TRUE(told_of(1));
  // The first wait is one second; the second two.
  clock.advance(std::chrono::milliseconds(999));
  settle();
  EXPECT_EQ(told.size(), 1u);
  clock.advance(std::chrono::milliseconds(1));
  ASSERT_TRUE(told_of(2));
  clock.advance(std::chrono::milliseconds(1999));
  settle();
  EXPECT_EQ(told.size(), 2u);
  clock.advance(std::chrono::milliseconds(1));
  ASSERT_TRUE(told_of(3));
  for (const auto& one : told) {
    EXPECT_EQ(one.end, SpoolEnd::failed);
    EXPECT_FALSE(one.why.empty());
  }
  EXPECT_EQ(spool->admit("ann", 10).why, Spool::Refused::not_ready);

  ASSERT_TRUE(disk.remove(directory / "someone's").ok());
  clock.advance(std::chrono::seconds(4));
  ASSERT_TRUE(told_of(4));
  EXPECT_EQ(told.back().end, SpoolEnd::done) << told.back().why;
  EXPECT_NE(spool->admit("ann", 10).body, nullptr);
}

TEST_F(ServeSpoolOpener, StopsTrying) {
  spoil();
  opener->start();
  ASSERT_TRUE(told_of(1));
  EXPECT_EQ(clock.watchers(), 1u);
  opener->stop();
  EXPECT_EQ(clock.watchers(), 0u);
  clock.advance(std::chrono::minutes(2));
  settle();
  EXPECT_EQ(told.size(), 1u);
}

TEST_F(ServeSpoolOpener, StartsOnce) {
  opener->start();
  EXPECT_THROW(opener->start(), std::logic_error);
}

}  // namespace
}  // namespace aonbharr::serve
