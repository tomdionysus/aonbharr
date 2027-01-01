//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Uploads and downloads over HTTP held in memory, on the simulated cluster, with the spool on a
// simulated disk: what the tests of uploads and of the servers' stop stand on.

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "aonbharr/serve/files.h"
#include "aonbharr/serve/spool.h"
#include "aonbharr/serve/uploads.h"
#include "aonbharr/test/fixtures/keys.h"
#include "aonbharr/test/fixtures/on_world.h"
#include "aonbharr/test/fixtures/serving.h"
#include "dannan/sched/class_gate.h"
#include "dannan/sched/worker_pool.h"
#include "dannan/test/fixtures/sim/disk.h"

namespace aonbharr::serve::test {

inline UploadsOptions small() {
  UploadsOptions out;
  out.extent_bytes = 512 * 1024;
  return out;
}

struct Served {
  std::shared_ptr<const names::Tenants> given = keyed({{"acme", 10}});
  UploadsOptions options = small();
  size_t size = 1;
  size_t replicas = names::test::default_replicas;
  std::chrono::milliseconds dead_after = names::test::soon_dropped;
  uint64_t spool_principal = 2 << 20;
  uint64_t spool_overall = 4 << 20;
  names::NamespaceOptions paths = {};
};

// Uploads and downloads of a cluster's namespace behind a real HTTP server, the spool on a simulated
// disk.
class Uploading : public HttpServing {
 public:
  explicit Uploading(Served setup = {}) : HttpServing(setup.given, setup.size, setup.paths, setup.replicas, setup.dead_after) {
    const auto executor = cluster.world.io.get_executor();
    dannan::sched::WorkerPoolConfig config;
    config.threads = 3;
    config.schedule = aonbharr::test::on_world(cluster.world);
    pool = std::make_unique<dannan::sched::WorkerPool>(config, gates, &time, nullptr, [] { return 0.0; });
    pool->start();
    SpoolOptions bounds;
    bounds.directory = "/var/spool/aonbharr";
    bounds.max_bytes = setup.spool_overall;
    bounds.principal_max_bytes = setup.spool_principal;
    spool = std::make_unique<Spool>(disk, *pool, time, dannan::status::ScopedLogger(log, "aonbharr.spool"), bounds);
    auto emptied = std::make_shared<std::optional<SpoolEnd>>();
    spool->empty(executor, [emptied](Spool::Emptied got) { *emptied = got.end; });
    EXPECT_TRUE(cluster.until([&] { return emptied->has_value(); }));
    EXPECT_EQ(*emptied, SpoolEnd::done);

    reads = std::make_unique<StoreReads>(cluster.stores.api(0));
    files = std::make_unique<Files>(
        *reads, *cluster.names, [this] { return current; }, executor, dannan::status::ScopedLogger(log, "aonbharr.serve"), FilesOptions{});
    uploads = std::make_unique<Uploads>(
        cluster.stores.api(0), *cluster.names, *spool, [this] { return current; }, executor, cluster.time, wall,
        [this] {
          drawn.fill(0x77);
          drawn[0] = ++draws;
          return drawn;
        },
        dannan::status::ScopedLogger(log, "aonbharr.uploads"), setup.options);
    dannan::http::Router router;
    files->add_routes(router);
    uploads->add_routes(router);
    start(std::move(router));
  }
  ~Uploading() {
    shut();
    uploads->stop();
    files->stop();
    uploads.reset();
    spool.reset();
    pool->stop();
  }

  static std::string head(const std::string& path, size_t length, const std::string& fields = root_key, const std::string& host = "acme.org") {
    return "PUT " + path + " HTTP/1.1\r\nHost: " + host + "\r\nContent-Length: " + std::to_string(length) + "\r\n" + fields + "\r\n";
  }
  Answer upload(const std::string& path, const std::string& body, const std::string& fields = root_key, const std::string& host = "acme.org") {
    const auto got = exchange(connect(), head(path, body.size(), fields, host) + body);
    EXPECT_TRUE(got) << "PUT " << path;
    return got.value_or(Answer{});
  }
  // The answer to a head whose body is never sent.
  Answer refused(const std::string& text) {
    const auto got = exchange(connect(), text);
    EXPECT_TRUE(got) << text;
    return got.value_or(Answer{});
  }
  Answer remove(const std::string& path, const std::string& fields = root_key) {
    return refused("DELETE " + path + " HTTP/1.1\r\nHost: acme.org\r\n" + fields + "\r\n");
  }

  // What an upload took goes back once its file is closed, which may be after its answer.
  bool spool_empties() {
    return cluster.until([&] { return spool->used() == 0; });
  }

  dannan::test::sim::Time time{cluster.world};
  dannan::test::sim::Disk disk{cluster.world.random};
  dannan::test::SteppedWall wall;
  names::UploadId drawn{};  // the last upload's id
  uint8_t draws = 0;
  dannan::sched::ClassGates gates{&time, {}, {}, [] { return 0.0; }};
  std::unique_ptr<dannan::sched::WorkerPool> pool;
  std::unique_ptr<Spool> spool;
  std::unique_ptr<StoreReads> reads;
  std::unique_ptr<Files> files;
  std::unique_ptr<Uploads> uploads;
};

}  // namespace aonbharr::serve::test

#define ASSERT_SERVES(serving, tenant) ASSERT_TRUE((serving).cluster.serves(tenant)) << (serving).cluster.describe(tenant)
