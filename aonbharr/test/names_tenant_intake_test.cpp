//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The daemon's half of `aonbharrd add-tenant`, against the note
// TODO/2026-12-07-namespace-and-entries.md ("The first tenants"): a record left in the node's state
// is written to the tenants' registers; it creates and never replaces; a file goes only once its
// write has committed; what is not a record is left and named, never shown; nothing is polled; a
// failure is tried again by the one policy, 1 s to 60 s apart (discipline 2).

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_intake.h"
#include "aonbharr/names/tenant_loader.h"
#include "dagda/context.h"
#include "dagda/test/fixtures/sim_nodes.h"
#include "dannan/identity/durable_file.h"
#include "dannan/sched/class_gate.h"
#include "dannan/sched/worker_pool.h"
#include "dannan/status/log.h"
#include "dannan/test/fixtures/recording_sink.h"
#include "dannan/test/fixtures/sim/disk.h"
#include "dannan/test/fixtures/stepped_time.h"

namespace aonbharr::names {
namespace {

namespace sim = dannan::test::sim;
using dannan::status::LogLevel;
using std::chrono::milliseconds;
using std::chrono::seconds;

const dannan::storage::Path directory = "/var/lib/aonbharr/tenants.d";
constexpr milliseconds deadline{10000};

Tenant serving(const std::string& host) {
  Tenant tenant;
  tenant.hosts = {host};
  tenant.entries_max = 1000;
  tenant.upload_max = 1 << 20;
  return tenant;
}

std::string record(const Tenant& tenant) {
  const auto bytes = encode(tenant);
  return {bytes.begin(), bytes.end()};
}

// Two simulated stores and an intake on the first, made but not asked. The registers are read and
// written from the second, as a space is opened once on a node.
class NamesTenantIntake : public ::testing::Test {
 protected:
  NamesTenantIntake() {
    nodes.start_all();
    EXPECT_TRUE(until([&] { return acquainted(); }));
    dannan::sched::WorkerPoolConfig config;
    config.threads = 3;
    config.schedule = [this](milliseconds after, std::function<void()> task) { world.after(static_cast<uint64_t>(after.count()), std::move(task)); };
    pool = std::make_unique<dannan::sched::WorkerPool>(config, gates, nullptr, &clock, [] { return 0.0; });
    pool->start();
    const auto opened = call<dagda::SpaceOpened>(
        [&](auto executor, auto done) { stores.api(1).registers().open(tenants_space, dagda::Context::Registers::defaults(), deadline, executor, done); });
    EXPECT_TRUE(opened && opened->opened);
    if (opened) space = opened->space;
    intake = std::make_unique<TenantIntake>(stores.api(0), disk, directory, *pool, world.io.get_executor(), clock,
                                            dannan::status::ScopedLogger(log, "aonbharr.tenants"));
  }
  ~NamesTenantIntake() override {
    intake->stop();
    pool->stop();
  }

  static sim::NetworkFaults faults() {
    sim::NetworkFaults out;
    out.max_delay_ms = 5;
    return out;
  }
  bool acquainted() {
    for (size_t i = 0; i < nodes.size(); ++i) {
      const auto roster = nodes.node(i).context().nodes().active();
      if (std::none_of(roster.begin(), roster.end(), [&](const auto& one) { return one.id == nodes.id(1 - i); })) return false;
    }
    return true;
  }
  template <class Done>
  bool until(Done&& done, milliseconds bound = seconds(30)) {
    return dagda::test::run_paced(world, std::forward<Done>(done), bound);
  }
  // Steps the world a while, for what must not happen.
  void settle() {
    (void)until([] { return false; }, milliseconds(500));
  }
  template <class T, class Start>
  std::optional<T> call(Start&& start) {
    auto result = std::make_shared<std::optional<T>>();
    start(world.io.get_executor(), [result](T value) { *result = std::move(value); });
    if (!until([&] { return result->has_value(); })) return std::nullopt;
    return *result;
  }

  void leave(const std::string& name, const std::string& contents) { dannan::identity::durable_create_file(directory / name, contents, disk); }
  bool waits(const std::string& name) { return disk.stat(directory / name).ok(); }
  size_t warnings() const { return log->lines(LogLevel::warn).size(); }

  // What the register of `id` holds on a node, the second unless said, none for nothing.
  std::optional<std::string> written(const std::string& id, size_t on = 1) {
    const auto head = call<dagda::HeadReadEvidence>(
        [&](auto executor, auto done) { stores.api(on).heads().read(space, dagda::HeadRead::converged, deadline, executor, done); });
    EXPECT_TRUE(head && head->finished);
    if (!head || !head->view) return std::nullopt;
    const auto read = call<dagda::RegisterRead>([&](auto executor, auto done) { stores.api(on).registers().get(space, id, deadline, executor, done); });
    EXPECT_TRUE(read && read->finished);
    if (!read || !read->value) return std::nullopt;
    return std::string(read->value->value.begin(), read->value->value.end());
  }
  void write(const std::string& id, const std::string& value) {
    const auto done = call<dagda::RegisterEvidence>([&](auto executor, auto ended) {
      stores.api(1).registers().commit(space, {dagda::heads::RegisterOp::put(id, dagda::store::Bytes(value.begin(), value.end()))}, deadline, executor, ended);
    });
    ASSERT_TRUE(done && done->mutation.finished);
  }

  sim::World world{11};
  sim::SimNodes nodes{world, 2, faults(), 0, 0, false};
  dagda::test::SimStore stores{nodes};
  sim::Disk disk{world.random};
  dannan::test::SteppedTime clock;  // the intake's and its workers', moved by hand
  std::shared_ptr<dannan::test::RecordingSink> log = std::make_shared<dannan::test::RecordingSink>();
  dannan::sched::ClassGates gates{{}, {}, &clock, [] { return 0.0; }};
  std::unique_ptr<dannan::sched::WorkerPool> pool;
  dagda::heads::SpaceId space{};
  std::unique_ptr<TenantIntake> intake;
};

TEST_F(NamesTenantIntake, WritesEachRecordLeftAndRemovesItsFile) {
  leave("acme", record(serving("acme.org")));
  leave("zed", record(serving("zed.org")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("acme") && !waits("zed"); }));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
  EXPECT_EQ(written("zed"), record(serving("zed.org")));
  EXPECT_EQ(warnings(), 0u);
  // Its removal is durable, so that a crash does not bring a request back.
  ASSERT_TRUE(until([&] { return log->count(LogLevel::info, "zed") == 1; }));
  disk.crash();
  EXPECT_FALSE(waits("acme"));
  EXPECT_FALSE(waits("zed"));
}

TEST_F(NamesTenantIntake, ALoaderOfTheSameNodeServesTheTenant) {
  TenantLoader loader(stores.api(0), world.io.get_executor(), clock, dannan::status::ScopedLogger(log, "aonbharr.tenants"), TenantLoaderOptions{},
                      [](const LoaderState&, std::shared_ptr<const Tenants>) {});
  leave("acme", record(serving("acme.org")));
  loader.start();
  intake->take_up();
  const bool served = until([&] {
    if (clock.watchers() > 0) clock.advance(seconds(60));  // either may find the other opening the space, and wait
    const auto now = loader.current();
    return now && now->records.contains("acme");
  });
  EXPECT_TRUE(served);
  loader.stop();
}

TEST_F(NamesTenantIntake, ATenantThatHasARecordKeepsIt) {
  write("acme", record(serving("acme.org")));
  leave("acme", record(serving("other.org")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return warnings() == 1; }));
  EXPECT_EQ(log->count(LogLevel::warn, "acme"), 1u);
  EXPECT_TRUE(waits("acme"));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
  clock.advance(seconds(120));
  settle();
  EXPECT_EQ(warnings(), 1u) << "not a failure, so not tried again";
}

TEST_F(NamesTenantIntake, AFileAlreadyWrittenIsOnlyRemoved) {
  write("acme", record(serving("acme.org")));
  leave("acme", record(serving("acme.org")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("acme"); }));
  EXPECT_EQ(warnings(), 0u);
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
}

TEST_F(NamesTenantIntake, WhatIsNotARecordIsLeftAndNamedOnly) {
  leave("Not An Id", record(serving("bad.org")));
  leave("garbled", "a secret someone put here");
  leave("long", std::string(tenant_max_bytes + 1, 'x'));
  ASSERT_TRUE(disk.make_directories(directory / "nested").ok());
  leave("zed", record(serving("zed.org")));
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("zed"); })) << "the others do not hold it up";
  EXPECT_EQ(written("zed"), record(serving("zed.org")));
  EXPECT_EQ(warnings(), 4u);
  for (const char* name : {"Not An Id", "garbled", "long", "nested"}) {
    EXPECT_TRUE(waits(name)) << name;
    EXPECT_EQ(log->count(LogLevel::warn, name), 1u) << name;
  }
  EXPECT_EQ(log->count(LogLevel::warn, "a secret"), 0u);
  EXPECT_FALSE(written("garbled"));
  EXPECT_FALSE(written("long"));
}

TEST_F(NamesTenantIntake, LooksOnlyWhenAsked) {
  // No directory is nothing waiting, not a failure.
  intake->take_up();
  settle();
  EXPECT_EQ(warnings(), 0u);
  leave("acme", record(serving("acme.org")));
  clock.advance(seconds(120));
  settle();
  EXPECT_TRUE(waits("acme"));
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("acme"); }));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
}

TEST_F(NamesTenantIntake, TriesAgainAfterTheDiskFails) {
  leave("acme", record(serving("acme.org")));
  disk.cut_after(0);
  intake->take_up();
  ASSERT_TRUE(until([&] { return warnings() == 1; }));
  ASSERT_TRUE(until([&] { return clock.watchers() == 1; }));
  disk.crash();  // the disk is back, with what was durable
  clock.advance(milliseconds(999));
  settle();
  EXPECT_TRUE(waits("acme"));
  clock.advance(milliseconds(1));
  ASSERT_TRUE(until([&] { return !waits("acme"); }));
  EXPECT_EQ(written("acme"), record(serving("acme.org")));
  EXPECT_EQ(warnings(), 1u);
}

// A commit is finished once this node holds it, the rest of the cluster owed it (Dagda's Space). The
// file was on this node alone, so it is worth no less as a register here.
TEST_F(NamesTenantIntake, AFileGoesOnceItsNodeHoldsTheRecordAndThePeersFollow) {
  leave("acme", record(serving("acme.org")));
  nodes.network().partition({{0}, {1}});
  intake->take_up();
  ASSERT_TRUE(until([&] { return !waits("acme"); }));
  EXPECT_EQ(written("acme", 0), record(serving("acme.org")));
  EXPECT_FALSE(written("acme", 1)) << "the partition stood";
  nodes.network().heal();
  ASSERT_TRUE(until([&] { return acquainted(); }));
  std::optional<std::string> followed;
  for (int tries = 0; tries < 20 && !followed; ++tries) {
    settle();
    followed = written("acme", 1);
  }
  EXPECT_EQ(followed, record(serving("acme.org")));
}

TEST_F(NamesTenantIntake, StopsTrying) {
  leave("acme", record(serving("acme.org")));
  disk.cut_after(0);
  intake->take_up();
  ASSERT_TRUE(until([&] { return clock.watchers() == 1; }));
  intake->stop();
  EXPECT_EQ(clock.watchers(), 0u);
  disk.crash();
  clock.advance(seconds(120));
  intake->take_up();
  settle();
  EXPECT_TRUE(waits("acme"));
}

}  // namespace
}  // namespace aonbharr::names
