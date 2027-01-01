//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// TODO/ACTIVE.md, "The operator's files over merged tenants", and the cluster design, 3.7: a node alone
// takes up what an operator left; a file made again after a crash, or a write whose end was not learnt, adds
// no second tenant, brings none back and undoes nobody's later change; what cannot be made is left and named,
// never shown; a file goes only while it holds what was read; and a failure is tried again on injected time
// (discipline 2). An order found made already is said to be, with how many members hold it.

#include <gtest/gtest.h>

#include <boost/asio/io_context.hpp>
#include <boost/asio/post.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant_files.h"
#include "aonbharr/names/tenant_order.h"
#include "aonbharr/test/fixtures/fake_claim_keys.h"
#include "aonbharr/test/fixtures/fake_tenant_space.h"
#include "dannan/identity/durable_file.h"
#include "dannan/sched/class_gate.h"
#include "dannan/test/fixtures/recording_sink.h"
#include "dannan/test/fixtures/sim/disk.h"
#include "dannan/test/fixtures/stepped_time.h"

namespace aonbharr::names {
namespace {

namespace sim = dannan::test::sim;
using dannan::status::LogLevel;
using std::chrono::seconds;

const dannan::storage::Path directory = "/var/lib/aonbharr/tenants.d";

Tenant serving(const std::string& host) {
  Tenant out;
  out.hosts = {host};
  return out;
}

TenantOrder referrer(const std::string& value) {
  TenantEdit out;
  out.change.headers = {{"referrer-policy", value}};
  return out;
}

class NamesTenantFiles : public ::testing::Test {
 protected:
  NamesTenantFiles() {
    pool.start();
    files = open();
  }
  ~NamesTenantFiles() override {
    files->stop();
    pool.stop();
  }

  std::unique_ptr<TenantFiles> open() {
    return std::make_unique<TenantFiles>(
        space, writes, disk, directory, pool, io.get_executor(), clock, wall, [] { return 0.0; }, dannan::status::ScopedLogger(log, "aonbharr.tenants"));
  }
  dannan::sched::WorkerPoolConfig on_io() {
    dannan::sched::WorkerPoolConfig config;
    config.threads = 3;
    config.schedule = [this](std::chrono::milliseconds, std::function<void()> task) { boost::asio::post(io, std::move(task)); };
    return config;
  }
  // Until nothing is left to do but wait for the clock.
  void run() {
    io.restart();
    io.run();
  }
  void take_up() {
    files->take_up();
    run();
  }
  void pass(seconds time) {
    clock.advance(time);
    run();
  }
  // As a power cut and a start would: only what was synced is there, and nothing is remembered.
  void restart() {
    files->stop();
    disk.crash();
    files = open();
  }

  void leave(const std::string& name, const std::string& contents) {
    if (waits(name)) {
      ASSERT_TRUE(disk.remove(directory / name).ok());
    }
    dannan::identity::durable_create_file(directory / name, contents, disk);
  }
  void leave(const std::string& name, const TenantOrder& order) {
    const auto bytes = encode(order);
    leave(name, std::string(bytes.begin(), bytes.end()));
  }
  bool waits(const std::string& name) { return disk.stat(directory / name).ok(); }

  std::map<TenantIdentity, NamedTenant> tenants() const { return tenants_of(space.entries).tenants; }
  std::string referrer_of(const TenantIdentity& identity) {
    const auto held = tenants().at(identity).record.headers;
    return held.empty() ? "" : held.front().value;
  }
  // Another node's change to the tenant, as it arrives here.
  void change_elsewhere(const TenantIdentity& identity, const TenantOrder& order) {
    auto wanted = tenants().at(identity);
    wanted.record = applied(std::get<TenantEdit>(order).change, wanted.record);
    for (const auto& [key, value] : change_tenant(identity, space.entries, wanted)) space.entries.insert_or_assign(key, value);
  }
  void add_acme() {
    leave("acme", TenantAdd{acme, serving("acme.org")});
    take_up();
    ASSERT_FALSE(waits("acme"));
    ASSERT_EQ(tenants().size(), 1U);
  }
  std::size_t warnings() const { return log->lines(LogLevel::warn).size(); }
  std::string told() const {
    std::string out = "the log:";
    for (const auto level : {LogLevel::debug, LogLevel::info, LogLevel::warn})
      for (const auto& line : log->lines(level)) out += "\n  " + line;
    return out;
  }

  const TenantIdentity acme{1};
  boost::asio::io_context io;
  sim::Random random{11};
  sim::Disk disk{random};
  dannan::test::SteppedTime clock;
  dannan::test::SteppedWall wall;
  std::shared_ptr<dannan::test::RecordingSink> log = std::make_shared<dannan::test::RecordingSink>();
  dannan::sched::ClassGates gates{&clock, {}, {}, [] { return 0.0; }};
  dannan::sched::WorkerPool pool{on_io(), gates, &clock, nullptr, [] { return 0.0; }};
  fixtures::FakeTenantSpace space;
  fixtures::FakeClaimKeys keys;
  TenantClaiming claiming{space, keys};
  TenantWrites writes{space, claiming, io.get_executor()};
  std::unique_ptr<TenantFiles> files;
};

TEST_F(NamesTenantFiles, ANodeAloneTakesUpAnAddAndThenItsChange) {
  space.held = 1;
  auto change = referrer("no-referrer");
  std::get<TenantEdit>(change).change.left = static_cast<int64_t>(wall.unix_ms() / 1000) - 90;
  leave("acme.change", change);
  leave("acme", TenantAdd{acme, serving("acme.org")});
  take_up();
  EXPECT_FALSE(waits("acme"));
  EXPECT_FALSE(waits("acme.change"));
  ASSERT_EQ(tenants().size(), 1U);
  EXPECT_EQ(tenants().at(acme).name, "acme");
  EXPECT_EQ(referrer_of(acme), "no-referrer");
  EXPECT_EQ(log->count(LogLevel::info, "1 of 3 members"), 2U) << told();
  EXPECT_EQ(log->count(LogLevel::info, "90 s after"), 1U) << told();
  EXPECT_EQ(warnings(), 0U) << told();
  // The removal is durable, so that a crash brings no order back.
  disk.crash();
  EXPECT_FALSE(waits("acme"));
  EXPECT_FALSE(waits("acme.change"));
}

TEST_F(NamesTenantFiles, ClaimsNotHadAreNamed) {
  keys.cut_off = true;
  leave("acme", TenantAdd{acme, serving("acme.org")});
  take_up();
  EXPECT_FALSE(waits("acme"));
  EXPECT_EQ(log->count(LogLevel::warn, "host/acme.org (waiting)"), 1U) << told();
}

TEST_F(NamesTenantFiles, AnAddWhoseEndWasNotLearntIsMadeAgainAsTheSameTenant) {
  space.lose_writes = true;
  leave("acme", TenantAdd{acme, serving("acme.org")});
  take_up();
  EXPECT_TRUE(waits("acme"));
  EXPECT_EQ(warnings(), 1U) << told();
  ASSERT_EQ(space.writes.size(), 1U);

  // It had been made after all, and the node stops before it learns so.
  space.lose_writes = false;
  for (const auto& [key, value] : space.writes.front()) space.entries.insert_or_assign(key, value);
  restart();
  take_up();
  EXPECT_FALSE(waits("acme"));
  EXPECT_EQ(tenants().size(), 1U);
  EXPECT_EQ(space.writes.size(), 1U);
  EXPECT_EQ(keys.holders().at("host/acme.org"), acme) << "the first try had not asked for its claims";
}

TEST_F(NamesTenantFiles, AnAddOfATenantThatHasEndedDoesNotBringItBack) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  for (const auto& [key, value] : end_tenant(acme)) space.entries.insert_or_assign(key, value);
  leave("acme", TenantAdd{acme, serving("acme.org")});  // as a crash before its removal would leave it
  take_up();
  EXPECT_FALSE(waits("acme"));
  EXPECT_TRUE(tenants().empty());
}

TEST_F(NamesTenantFiles, AnAddOfANameInUseIsLeftAndNamedOnce) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  leave("acme", TenantAdd{{2}, serving("other.org")});
  take_up();
  EXPECT_TRUE(waits("acme"));
  EXPECT_EQ(tenants().size(), 1U);
  EXPECT_EQ(log->count(LogLevel::warn, "acme"), 1U) << told();
  pass(seconds(120));
  EXPECT_EQ(warnings(), 1U) << "not a failure, so not tried again";
}

TEST_F(NamesTenantFiles, AChangeMadeAgainDoesNotUndoALaterOne) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  leave("acme.change", referrer("no-referrer"));
  space.lose_writes = true;
  take_up();
  ASSERT_TRUE(waits("acme.change"));
  space.lose_writes = false;

  // It had been made, and another node has changed the same field since.
  change_elsewhere(acme, referrer("no-referrer"));
  change_elsewhere(acme, referrer("origin"));
  restart();
  const auto writes_before = space.writes.size();
  take_up();
  EXPECT_EQ(referrer_of(acme), "origin");
  EXPECT_EQ(space.writes.size(), writes_before);
  EXPECT_TRUE(waits("acme.change"));
  EXPECT_EQ(log->count(LogLevel::warn, "referrer-policy"), 1U) << told();
  EXPECT_EQ(log->count(LogLevel::warn, "origin"), 0U) << "a value is never logged";
}

TEST_F(NamesTenantFiles, AChangeToOtherFieldsDoesNotStandInItsWay) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  leave("acme.change", referrer("no-referrer"));
  space.lose_writes = true;
  take_up();
  space.lose_writes = false;
  TenantEdit other;
  other.change.index = "start.html";
  change_elsewhere(acme, other);
  pass(seconds(2));
  EXPECT_FALSE(waits("acme.change")) << told();
  EXPECT_EQ(referrer_of(acme), "no-referrer");
  EXPECT_EQ(tenants().at(acme).record.index, "start.html");
}

TEST_F(NamesTenantFiles, AChangeFoundMadeIsOnlyRemoved) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  change_elsewhere(acme, referrer("no-referrer"));
  leave("acme.change", referrer("no-referrer"));
  const auto writes_before = space.writes.size();
  take_up();
  EXPECT_FALSE(waits("acme.change"));
  EXPECT_EQ(space.writes.size(), writes_before);
}

TEST_F(NamesTenantFiles, AChangeFoundMadeSaysHowManyHoldIt) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  change_elsewhere(acme, referrer("no-referrer"));
  leave("acme.change", referrer("no-referrer"));
  space.held = 2;
  take_up();
  EXPECT_FALSE(waits("acme.change"));
  EXPECT_EQ(log->count(LogLevel::info, "so already, and 2 of 3 members hold it"), 1U) << told();
}

TEST_F(NamesTenantFiles, AChangeFoundMadeWhoseHoldersAreNotKnownIsLeft) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  change_elsewhere(acme, referrer("no-referrer"));
  leave("acme.change", referrer("no-referrer"));
  space.unheld = true;
  take_up();
  EXPECT_TRUE(waits("acme.change"));
  EXPECT_EQ(warnings(), 1U) << told();
}

TEST_F(NamesTenantFiles, AChangeByANameNobodyOrTwoHaveIsLeft) {
  leave("acme.change", referrer("no-referrer"));
  take_up();
  EXPECT_TRUE(waits("acme.change"));
  EXPECT_EQ(log->count(LogLevel::warn, "no such tenant"), 1U) << told();

  // Two sides of a split each made one.
  for (const TenantIdentity& identity : {TenantIdentity{1}, TenantIdentity{2}}) {
    NamedTenant one;
    one.name = "acme";
    for (const auto& [key, value] : make_tenant(identity, one)) space.entries.insert_or_assign(key, value);
  }
  take_up();
  EXPECT_TRUE(waits("acme.change"));
  EXPECT_EQ(log->count(LogLevel::warn, "two tenants"), 1U) << told();
  EXPECT_TRUE(space.writes.empty());
}

TEST_F(NamesTenantFiles, WhatIsNotAnOrderIsLeftAndNamedOnly) {
  leave("Not A Name", TenantAdd{{3}, serving("bad.org")});
  leave("garbled", "a secret someone put here");
  leave("long", std::string(tenant_order_max_bytes + 1, 'x'));
  leave("swapped", referrer("no-referrer"));
  ASSERT_TRUE(disk.make_directories(directory / "nested").ok());
  leave("zed", TenantAdd{{4}, serving("zed.org")});
  take_up();
  EXPECT_FALSE(waits("zed")) << "the others do not hold it up";
  for (const char* name : {"Not A Name", "garbled", "long", "swapped", "nested"}) {
    EXPECT_TRUE(waits(name)) << name;
    EXPECT_EQ(log->count(LogLevel::warn, std::string("\"") + name + "\""), 1U) << name;
  }
  EXPECT_EQ(log->count(LogLevel::warn, "secret"), 0U);
}

TEST_F(NamesTenantFiles, WhatCannotBeReadIsTriedAgainOnTheClock) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  space.unreadable = true;
  leave("acme.change", referrer("no-referrer"));
  take_up();
  EXPECT_EQ(warnings(), 1U) << told();
  pass(seconds(2));
  EXPECT_EQ(warnings(), 1U) << "logged once when it begins";
  space.unreadable = false;
  run();
  EXPECT_TRUE(waits("acme.change")) << "only the clock brings the next try";
  pass(seconds(60));
  EXPECT_FALSE(waits("acme.change")) << told();
  EXPECT_EQ(referrer_of(acme), "no-referrer");
}

TEST_F(NamesTenantFiles, AFileReplacedWhileItsWriteIsMadeIsTakenUpInItsTurn) {
  ASSERT_NO_FATAL_FAILURE(add_acme());
  leave("acme.change", referrer("no-referrer"));
  int times = 0;
  space.before_write = [&] {
    if (++times == 1) leave("acme.change", referrer("origin"));
  };
  take_up();
  EXPECT_EQ(times, 2);
  EXPECT_EQ(referrer_of(acme), "origin");
  EXPECT_FALSE(waits("acme.change"));
}

TEST_F(NamesTenantFiles, NothingIsTakenUpOnceStopped) {
  space.unreadable = true;
  leave("acme.change", referrer("no-referrer"));
  take_up();
  ASSERT_EQ(clock.watchers(), 1U);
  files->stop();
  EXPECT_EQ(clock.watchers(), 0U);
  space.unreadable = false;
  pass(seconds(120));
  take_up();
  EXPECT_TRUE(waits("acme.change"));
  EXPECT_TRUE(space.writes.empty());
}

}  // namespace
}  // namespace aonbharr::names
