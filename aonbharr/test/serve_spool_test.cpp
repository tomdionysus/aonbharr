//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The spool against the note TODO/2026-12-07-namespace-and-entries.md, "The spool": an upload's
// whole length taken from a principal's bound and an overall one before its first byte, a file with
// no name while it is held, a directory emptied and counted at start (discipline 3), and disk work
// on the worker pool with a deadline (law 2). On Dannan's simulated disk, its pool on the simulated
// world's schedule.

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/serve/spool.h"
#include "aonbharr/test/fixtures/on_world.h"
#include "dannan/identity/crypto.h"
#include "dannan/sched/class_gate.h"
#include "dannan/sched/worker_pool.h"
#include "dannan/test/fixtures/recording_sink.h"
#include "dannan/test/fixtures/sim/disk.h"
#include "dannan/test/fixtures/sim/world.h"

namespace {

using aonbharr::serve::Spool;
using aonbharr::serve::spool_charge_min_bytes;
using aonbharr::serve::SpoolEnd;
using aonbharr::serve::SpoolOptions;
using Refused = Spool::Refused;
namespace sim = dannan::test::sim;

constexpr uint64_t kib = 1024;
const dannan::storage::Path directory = "/var/spool/aonbharr";

SpoolOptions bounds(uint64_t principal = 64 * kib, uint64_t overall = 96 * kib) {
  SpoolOptions out;
  out.directory = directory;
  out.max_bytes = overall;
  out.principal_max_bytes = principal;
  out.deadline = std::chrono::milliseconds(1000);
  return out;
}

std::span<const uint8_t> bytes_of(const std::string& text) { return {reinterpret_cast<const uint8_t*>(text.data()), text.size()}; }
std::string text_of(const dagda::store::Bytes& bytes) { return {bytes.begin(), bytes.end()}; }

class ServeSpool : public ::testing::Test {
 protected:
  ~ServeSpool() override { pool->stop(); }

  std::unique_ptr<dannan::sched::WorkerPool> make_pool(size_t foreground_queue = 64) {
    dannan::sched::WorkerPoolConfig config;
    config.threads = 3;
    config.queue_bound[static_cast<size_t>(dannan::sched::WorkClass::foreground)] = foreground_queue;
    config.schedule = aonbharr::test::on_world(world);
    return std::make_unique<dannan::sched::WorkerPool>(config, gates, &time, nullptr, [] { return 0.0; });
  }
  std::unique_ptr<Spool> make_spool(SpoolOptions options = bounds()) {
    return std::make_unique<Spool>(disk, *pool, time, dannan::status::ScopedLogger(log, "aonbharr.spool"), std::move(options));
  }
  // Waits for a completion that must come.
  template <class T>
  T wait(const std::shared_ptr<std::optional<T>>& got) {
    EXPECT_TRUE(world.run_until([&] { return got->has_value(); }, 10000)) << "no completion";
    return got->value_or(T{});
  }
  template <class T>
  static std::pair<std::shared_ptr<std::optional<T>>, Spool::Done<T>> slot() {
    auto got = std::make_shared<std::optional<T>>();
    return {got, [got](T value) {
              EXPECT_FALSE(got->has_value()) << "completed twice";
              *got = std::move(value);
            }};
  }
  Spool::Emptied empty(Spool& spool) {
    auto [got, done] = slot<Spool::Emptied>();
    spool.empty(world.io.get_executor(), std::move(done));
    return wait(got);
  }
  std::unique_ptr<Spool> ready(SpoolOptions options = bounds()) {
    pool->start();
    auto spool = make_spool(std::move(options));
    const auto emptied = empty(*spool);
    EXPECT_EQ(emptied.end, SpoolEnd::done) << emptied.why;
    return spool;
  }
  Spool::Ended append(Spool::Body& body, std::string piece) {
    auto [got, done] = slot<Spool::Ended>();
    body.append(std::move(piece), world.io.get_executor(), std::move(done));
    return wait(got);
  }
  Spool::ReadBack read(Spool::Body& body, uint64_t offset, size_t size) {
    auto [got, done] = slot<Spool::ReadBack>();
    body.read(offset, size, world.io.get_executor(), std::move(done));
    return wait(got);
  }
  void settle() {
    world.run_until([] { return false; }, 10000);
  }
  void leave(const std::string& name) {
    ASSERT_TRUE(disk.make_directories(directory).ok());
    auto made = disk.open(directory / name, dannan::storage::OpenMode::creating());
    ASSERT_TRUE(made.ok());
    ASSERT_TRUE(made.value()->append(bytes_of("left")).ok());
  }
  std::vector<std::string> names() {
    std::vector<std::string> out;
    const auto listed = disk.list(directory);
    EXPECT_TRUE(listed.ok());
    if (listed.ok())
      for (const auto& entry : listed.value()) out.push_back(entry.name);
    return out;
  }

  sim::World world{7};
  sim::Time time{world};
  sim::Disk disk{world.random};
  std::shared_ptr<dannan::test::RecordingSink> log = std::make_shared<dannan::test::RecordingSink>();
  dannan::sched::ClassGates gates{&time, {}, {}, [] { return 0.0; }};
  std::unique_ptr<dannan::sched::WorkerPool> pool = make_pool();
};

TEST_F(ServeSpool, NothingIsAdmittedBeforeTheDirectoryIsEmptied) {
  pool->start();
  const auto spool = make_spool();
  const auto early = spool->admit("ann", 10);
  EXPECT_EQ(early.body, nullptr);
  EXPECT_EQ(early.why, Refused::not_ready);
  EXPECT_EQ(empty(*spool).end, SpoolEnd::done);
  const auto admitted = spool->admit("ann", 10);
  EXPECT_EQ(admitted.why, Refused::none);
  ASSERT_NE(admitted.body, nullptr);
  EXPECT_EQ(admitted.body->length(), 10u);
}

TEST_F(ServeSpool, AStartMakesTheDirectoryAndItsPath) {
  ready();
  const auto made = disk.stat(directory);
  ASSERT_TRUE(made.ok());
  EXPECT_EQ(made.value().type, dannan::storage::EntryType::directory);
}

TEST_F(ServeSpool, AStartRemovesWhatACrashLeftAndCountsIt) {
  leave("upload-1");
  leave("upload-22");
  pool->start();
  const auto spool = make_spool();
  const auto emptied = empty(*spool);
  EXPECT_EQ(emptied.end, SpoolEnd::done) << emptied.why;
  EXPECT_EQ(emptied.removed, 2u);
  EXPECT_TRUE(names().empty());
  EXPECT_NE(log->text().find("2"), std::string::npos) << "the count is logged";
}

TEST_F(ServeSpool, ADirectoryHoldingAnythingElseIsLeftAsItIs) {
  leave("upload-1");
  pool->start();
  for (const auto& other : std::vector<std::string>{"holiday.jpg", "upload-", "upload-1x"}) {
    leave(other);
    const auto spool = make_spool();
    const auto emptied = empty(*spool);
    EXPECT_EQ(emptied.end, SpoolEnd::failed) << other;
    EXPECT_NE(emptied.why.find(other), std::string::npos) << emptied.why;
    EXPECT_EQ(names().size(), 2u) << other;
    EXPECT_EQ(spool->admit("ann", 1).why, Refused::not_ready);
    ASSERT_TRUE(disk.remove(directory / other).ok());
    // Put right, the same spool starts.
    EXPECT_EQ(empty(*spool).end, SpoolEnd::done);
    leave("upload-1");
  }
}

TEST_F(ServeSpool, ABodyComesBackAsItWasSentWithItsDigest) {
  const auto spool = ready();
  const std::string first(5000, 'a'), second = "the middle", third(300, 'z');
  const auto whole = first + second + third;
  const auto admitted = spool->admit("ann", whole.size());
  ASSERT_NE(admitted.body, nullptr);
  auto& body = *admitted.body;
  for (const auto& piece : {first, second, third}) EXPECT_EQ(append(body, piece).end, SpoolEnd::done);
  EXPECT_EQ(body.finish(), dannan::identity::sha256(bytes_of(whole)));
  const auto all = read(body, 0, whole.size());
  EXPECT_EQ(all.end, SpoolEnd::done) << all.why;
  EXPECT_EQ(text_of(all.bytes), whole);
  EXPECT_EQ(text_of(read(body, 5000, 10).bytes), second);
}

TEST_F(ServeSpool, TwoBodiesAreApart) {
  const auto spool = ready();
  const auto one = spool->admit("ann", 3), two = spool->admit("ann", 3);
  ASSERT_NE(one.body, nullptr);
  ASSERT_NE(two.body, nullptr);
  EXPECT_EQ(append(*one.body, "one").end, SpoolEnd::done);
  EXPECT_EQ(append(*two.body, "two").end, SpoolEnd::done);
  EXPECT_EQ(text_of(read(*one.body, 0, 3).bytes), "one");
  EXPECT_EQ(text_of(read(*two.body, 0, 3).bytes), "two");
}

TEST_F(ServeSpool, AnEmptyBodyTouchesNoDisk) {
  const auto spool = ready();
  const auto before = disk.operations();
  {
    const auto admitted = spool->admit("ann", 0);
    ASSERT_NE(admitted.body, nullptr);
    EXPECT_EQ(admitted.body->finish(), dannan::identity::sha256({}));
    const auto all = read(*admitted.body, 0, 0);
    EXPECT_EQ(all.end, SpoolEnd::done) << all.why;
    EXPECT_TRUE(all.bytes.empty());
  }
  settle();
  EXPECT_EQ(disk.operations(), before);
  EXPECT_EQ(spool->used(), 0u);
}

TEST_F(ServeSpool, AHeldFileHasNoName) {
  const auto spool = ready();
  const auto admitted = spool->admit("ann", 8);
  ASSERT_NE(admitted.body, nullptr);
  EXPECT_EQ(append(*admitted.body, "half").end, SpoolEnd::done);
  EXPECT_TRUE(names().empty());
  EXPECT_EQ(append(*admitted.body, "more").end, SpoolEnd::done);
  EXPECT_EQ(text_of(read(*admitted.body, 0, 8).bytes), "halfmore");
}

TEST_F(ServeSpool, TheWholeLengthIsTakenBeforeTheFirstByte) {
  const auto spool = ready(bounds(64 * kib, 96 * kib));
  EXPECT_EQ(spool->admit("ann", 64 * kib + 1).why, Refused::too_large);
  EXPECT_EQ(spool->used(), 0u);
  auto ann = spool->admit("ann", 40 * kib);
  ASSERT_NE(ann.body, nullptr);
  EXPECT_EQ(spool->used(), 40 * kib);
  EXPECT_EQ(spool->admit("ann", 24 * kib + 1).why, Refused::principal_full);
  auto rest = spool->admit("ann", 24 * kib);  // to the bound exactly
  ASSERT_NE(rest.body, nullptr);
  EXPECT_EQ(spool->admit("bob", 32 * kib + 1).why, Refused::full);
  const auto bob = spool->admit("bob", 32 * kib);
  ASSERT_NE(bob.body, nullptr);
  EXPECT_EQ(spool->used(), 96 * kib);
  // What is dropped is room again, for its principal and for everyone.
  ann.body.reset();
  settle();
  EXPECT_EQ(spool->used(), 56 * kib);
  EXPECT_EQ(spool->admit("ann", 40 * kib + 1).why, Refused::principal_full);
  EXPECT_NE(spool->admit("cat", 40 * kib).body, nullptr);
}

// A body sent in chunks (RFC 9112 7.1) says its length only at its end: it takes the most it may be,
// and once finished holds only what came.
TEST_F(ServeSpool, ABodyOfUnknownLengthTakesItsMostAndGivesBackWhatItDidNotUse) {
  const auto spool = ready(bounds(64 * kib, 96 * kib));
  auto admitted = spool->admit("ann", 40 * kib, Spool::Length::at_most);
  ASSERT_NE(admitted.body, nullptr);
  auto& body = *admitted.body;
  EXPECT_EQ(spool->used(), 40 * kib);
  const std::string sent = "a short one";
  EXPECT_EQ(append(body, sent).end, SpoolEnd::done);
  EXPECT_EQ(body.finish(), dannan::identity::sha256(bytes_of(sent)));
  EXPECT_EQ(body.length(), sent.size());
  EXPECT_EQ(spool->used(), spool_charge_min_bytes);
  EXPECT_EQ(text_of(read(body, 0, sent.size()).bytes), sent);

  // No more than its most, and a body of a known length is still all of it or not finished.
  const auto small = spool->admit("ann", 8, Spool::Length::at_most);
  ASSERT_NE(small.body, nullptr);
  EXPECT_THROW(small.body->append(std::string(9, 'a'), world.io.get_executor(), [](Spool::Ended) {}), std::length_error);
  const auto exact = spool->admit("bob", 8);
  ASSERT_NE(exact.body, nullptr);
  EXPECT_EQ(append(*exact.body, "half").end, SpoolEnd::done);
  EXPECT_THROW((void)exact.body->finish(), std::logic_error);

  admitted.body.reset();
  settle();
  EXPECT_EQ(spool->used(), 2 * spool_charge_min_bytes);
}

TEST_F(ServeSpool, ALengthNearTheTopOfItsTypeIsTooLarge) {
  const auto spool = ready();
  const auto held = spool->admit("ann", 10);
  EXPECT_EQ(spool->admit("ann", UINT64_MAX).why, Refused::too_large);
}

TEST_F(ServeSpool, ASmallBodyTakesTheLeastThatABodyTakes) {
  const auto spool = ready(bounds(2 * spool_charge_min_bytes, 3 * spool_charge_min_bytes));
  const auto one = spool->admit("ann", 0), two = spool->admit("ann", 1);
  ASSERT_NE(one.body, nullptr);
  ASSERT_NE(two.body, nullptr);
  EXPECT_EQ(spool->used(), 2 * spool_charge_min_bytes);
  EXPECT_EQ(spool->admit("ann", 0).why, Refused::principal_full);
}

TEST_F(ServeSpool, ABodyDroppedInAnAppendGivesItsRoomBackWhenTheDiskIsDone) {
  const auto spool = ready();
  auto admitted = spool->admit("ann", 10);
  ASSERT_NE(admitted.body, nullptr);
  ASSERT_EQ(append(*admitted.body, "first").end, SpoolEnd::done);
  auto [got, done] = slot<Spool::Ended>();
  admitted.body->append("later", world.io.get_executor(), std::move(done));
  admitted.body.reset();
  EXPECT_EQ(spool->used(), spool_charge_min_bytes) << "its file is still open";
  settle();
  EXPECT_TRUE(got->has_value()) << "its completion still comes";
  EXPECT_EQ(spool->used(), 0u);
}

TEST_F(ServeSpool, ABodyOutlivesItsSpool) {
  auto spool = ready();
  const auto admitted = spool->admit("ann", 4);
  ASSERT_NE(admitted.body, nullptr);
  spool.reset();
  EXPECT_EQ(append(*admitted.body, "kept").end, SpoolEnd::done);
  EXPECT_EQ(text_of(read(*admitted.body, 0, 4).bytes), "kept");
}

TEST_F(ServeSpool, AFullDiskIsNoRoomAndNotAFailure) {
  sim::Disk small(world.random, 100);
  pool->start();
  Spool spool(small, *pool, time, dannan::status::ScopedLogger(log, "aonbharr.spool"), bounds());
  ASSERT_EQ(empty(spool).end, SpoolEnd::done);
  const auto admitted = spool.admit("ann", 200);
  ASSERT_NE(admitted.body, nullptr);
  const auto ended = append(*admitted.body, std::string(200, 'x'));
  EXPECT_EQ(ended.end, SpoolEnd::no_room);
  EXPECT_FALSE(ended.why.empty());
  EXPECT_THROW(append(*admitted.body, "x"), std::logic_error) << "a body that failed can only be dropped";
}

TEST_F(ServeSpool, AFailedDiskIsAFailureAndLogged) {
  const auto spool = ready();
  const auto admitted = spool->admit("ann", 8);
  ASSERT_NE(admitted.body, nullptr);
  ASSERT_EQ(append(*admitted.body, "half").end, SpoolEnd::done);
  disk.cut_after(0);
  const auto ended = append(*admitted.body, "more");
  EXPECT_EQ(ended.end, SpoolEnd::failed);
  EXPECT_FALSE(ended.why.empty());
  EXPECT_GE(log->count(dannan::status::LogLevel::error, "spool"), 1u);
}

// The pool's schedule, as Dannan's contract::Schedule asks of one.
TEST_F(ServeSpool, ItsScheduleGivesACancelThatDropsTheTask) {
  const auto schedule = aonbharr::test::on_world(world);
  auto held = std::make_shared<int>(0);
  const auto cancel = schedule(std::chrono::milliseconds(5), [held] { ++*held; });
  const auto kept = schedule(std::chrono::milliseconds(5), [held] { *held += 10; });
  ASSERT_TRUE(cancel);
  EXPECT_EQ(held.use_count(), 3);
  cancel();
  EXPECT_EQ(held.use_count(), 2) << "a cancelled task still holds what it was given";
  cancel();
  EXPECT_TRUE(world.run_until([&] { return held.use_count() == 1; }, 100));
  EXPECT_EQ(*held, 10) << "the cancelled task ran, or the other did not";
  kept();
}

TEST_F(ServeSpool, WorkNoWorkerTookInTimeIsUnavailable) {
  // Every turn of this pool comes after the operation's deadline.
  dannan::sched::WorkerPoolConfig config;
  config.schedule = [on = aonbharr::test::on_world(world)](std::chrono::milliseconds, std::function<void()> task) {
    return on(std::chrono::milliseconds(1001), std::move(task));
  };
  dannan::sched::WorkerPool late(config, gates, &time, nullptr, [] { return 0.0; });
  late.start();
  Spool spool(disk, late, time, dannan::status::ScopedLogger(log, "aonbharr.spool"), bounds());
  const auto emptied = empty(spool);
  EXPECT_EQ(emptied.end, SpoolEnd::unavailable);
  EXPECT_FALSE(emptied.why.empty());
  EXPECT_EQ(spool.admit("ann", 1).why, Refused::not_ready);
  EXPECT_EQ(disk.operations(), 0u);
  late.stop();
}

TEST_F(ServeSpool, APoolThatTakesNoMoreIsUnavailable) {
  const auto spool = ready();
  const auto admitted = spool->admit("ann", 4);
  ASSERT_NE(admitted.body, nullptr);
  pool->stop();
  const auto ended = append(*admitted.body, "late");
  EXPECT_EQ(ended.end, SpoolEnd::unavailable);
  EXPECT_FALSE(ended.why.empty());
}

TEST_F(ServeSpool, ABodyDroppedAfterThePoolStoppedStillGivesItsRoomBack) {
  const auto spool = ready();
  auto admitted = spool->admit("ann", 4);
  ASSERT_NE(admitted.body, nullptr);
  ASSERT_EQ(append(*admitted.body, "kept").end, SpoolEnd::done);
  pool->stop();
  admitted.body.reset();
  EXPECT_EQ(spool->used(), 0u);
}

TEST_F(ServeSpool, ACallOutOfTurnThrows) {
  const auto spool = ready();
  EXPECT_THROW(spool->empty(world.io.get_executor(), [](Spool::Emptied) {}), std::logic_error);
  const auto admitted = spool->admit("ann", 8);
  ASSERT_NE(admitted.body, nullptr);
  auto& body = *admitted.body;
  EXPECT_THROW(body.finish(), std::logic_error) << "before all of it is here";
  EXPECT_THROW(body.append("nine char", world.io.get_executor(), [](Spool::Ended) {}), std::length_error);
  auto [got, done] = slot<Spool::Ended>();
  body.append("four", world.io.get_executor(), std::move(done));
  EXPECT_THROW(body.append("four", world.io.get_executor(), [](Spool::Ended) {}), std::logic_error) << "while one runs";
  EXPECT_EQ(wait(got).end, SpoolEnd::done);
  EXPECT_THROW(body.read(0, 5, world.io.get_executor(), [](Spool::ReadBack) {}), std::out_of_range);
  EXPECT_THROW(body.read(UINT64_MAX, 2, world.io.get_executor(), [](Spool::ReadBack) {}), std::out_of_range);
  EXPECT_EQ(append(body, "more").end, SpoolEnd::done);
  body.finish();
  EXPECT_THROW(body.finish(), std::logic_error) << "once";
}

TEST_F(ServeSpool, OptionsOutOfBoundsAreRefused) {
  EXPECT_NO_THROW(make_spool(bounds(spool_charge_min_bytes, spool_charge_min_bytes)));
  EXPECT_THROW(make_spool(bounds(spool_charge_min_bytes - 1, 96 * kib)), std::invalid_argument);
  EXPECT_THROW(make_spool(bounds(96 * kib, 64 * kib)), std::invalid_argument) << "a principal's past everyone's";
  auto nowhere = bounds();
  nowhere.directory.clear();
  EXPECT_THROW(make_spool(nowhere), std::invalid_argument);
  auto relative = bounds();
  relative.directory = "spool";
  EXPECT_THROW(make_spool(relative), std::invalid_argument);
  auto never = bounds();
  never.deadline = std::chrono::milliseconds(0);
  EXPECT_THROW(make_spool(never), std::invalid_argument);
}

}  // namespace
