//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The drain of the two servers, over connections held in memory, against the note
// TODO/2026-12-07-namespace-and-entries.md ("Operating", Drain) and the specification's 5.9: a
// download in flight is finished, an upload not yet acknowledged is answered 503, and /health says
// draining until the files server has finished.

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>

#include "aonbharr/serve/drain.h"
#include "aonbharr/test/fixtures/uploading.h"
#include "dannan/status/readiness.h"
#include "dannan/test/fixtures/stepped_time.h"

namespace {

using namespace aonbharr::serve::test;
using namespace aonbharr::serve;
using std::chrono::milliseconds;

// The files server of `Uploading`, and an operations server beside it as the root has one.
class Draining : public Uploading {
 public:
  Draining() : readiness(&wall), operations_listener(cluster.world.io, operations_config(), &cluster.time) {
    dannan::http::ServerOptions bounds;
    bounds.time = &cluster.time;
    operations = std::make_shared<dannan::http::Server>(cluster.world.io.get_executor(), bounds, dannan::http::Router{}, &readiness,
                                                        dannan::status::ScopedLogger(log, "http"));
    operations->serve(operations_listener);
  }
  ~Draining() {
    shut();  // first, as the files server's end is what stops the operations server in a drain
    if (!operations) return;
    auto stopped = std::make_shared<bool>(false);
    on_io([this, stopped] { operations->stop([stopped] { *stopped = true; }); });
    EXPECT_TRUE(cluster.until([&] { return *stopped; }));
  }
  static dannan::listen::ListenerConfig operations_config() {
    auto out = config();
    out.name = "operations";
    return out;
  }
  void drain() {
    readiness.drain(true);
    on_io([this] { aonbharr::serve::drain(*server, *uploads, operations, [this] { ++drained; }); });
  }
  Answer health() {
    auto made = operations_listener.inject(cluster.world.io.get_executor());
    auto client = std::make_shared<Client>();
    client->carrier = std::move(made.client);
    client->link = std::move(made.link);
    return exchange(client, "GET /health HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n").value_or(Answer{});
  }

  dannan::test::SteppedWall wall;
  dannan::status::Readiness readiness;
  dannan::listen::StreamListener operations_listener;
  std::shared_ptr<dannan::http::Server> operations;
  int drained = 0;
};

}  // namespace

TEST(ServeDrain, ADownloadInFlightIsFinishedAndHealthSaysDrainingUntilItIs) {
  Draining serving;
  ASSERT_SERVES(serving, "acme");
  const std::string bytes(500'000, 'a');
  ASSERT_EQ(serving.upload("/large", bytes).result_int(), 201u);

  dannan::listen::MemoryOptions slow;
  slow.capacity = 4096;
  const auto client = serving.connect(slow);
  const auto download = serving.begin(client, "GET /large HTTP/1.1\r\nHost: acme.org\r\n\r\n");
  ASSERT_TRUE(serving.cluster.until([&] { return download.parser->is_header_done(); }));
  client->link->stall();

  serving.drain();
  EXPECT_THROW((void)serving.connect(), std::logic_error) << "the files server takes no more";
  serving.cluster.run_for(milliseconds(200));
  EXPECT_FALSE(download.ended->has_value());
  EXPECT_EQ(serving.drained, 0);
  const auto health = serving.health();
  EXPECT_EQ(health.result_int(), 503u);
  EXPECT_NE(health.body().find("draining"), std::string::npos) << health.body();

  client->link->resume();
  const auto whole = serving.finish(download);
  ASSERT_TRUE(whole) << "the download was cut off";
  EXPECT_TRUE(whole->body() == bytes);
  EXPECT_TRUE(serving.cluster.until([&] { return serving.drained != 0; }));
  EXPECT_THROW((void)serving.health(), std::logic_error) << "the operations server has stopped too";
  serving.cluster.run_for(milliseconds(200));
  EXPECT_EQ(serving.drained, 1);
}

TEST(ServeDrain, AnUploadNotYetAcknowledgedIsAnsweredAndNotCutOff) {
  Draining serving;
  ASSERT_SERVES(serving, "acme");
  const auto client = serving.connect();
  const auto go_on = serving.exchange(client, Uploading::head("/a", 10'000, root_key + "Expect: 100-continue\r\n"));
  ASSERT_TRUE(go_on);
  ASSERT_EQ(go_on->result_int(), 100u);
  const auto upload = serving.begin(client, std::string(5000, 'a'));
  serving.cluster.run_for(milliseconds(50));
  ASSERT_FALSE(upload.ended->has_value());

  serving.drain();
  // Well inside the 30 s a body may stand still: it is told, not left to time out.
  EXPECT_TRUE(serving.cluster.until([&] { return upload.ended->has_value(); }, std::chrono::seconds(5)));
  const auto answer = serving.finish(upload);
  ASSERT_TRUE(answer) << "the upload was cut off";
  EXPECT_EQ(answer->result_int(), 503u);
  EXPECT_TRUE(serving.cluster.until([&] { return serving.drained == 1; }));
  EXPECT_TRUE(serving.spool_empties());
}

// What the root does with a drain its deadline has passed: the operations server goes, and the files
// server's end comes after it.
TEST(ServeDrain, ADrainLeftBehindDoesNotHoldTheOperationsServer) {
  Draining serving;
  ASSERT_SERVES(serving, "acme");
  const std::string bytes(500'000, 'a');
  ASSERT_EQ(serving.upload("/large", bytes).result_int(), 201u);
  dannan::listen::MemoryOptions slow;
  slow.capacity = 4096;
  const auto client = serving.connect(slow);
  const auto download = serving.begin(client, "GET /large HTTP/1.1\r\nHost: acme.org\r\n\r\n");
  ASSERT_TRUE(serving.cluster.until([&] { return download.parser->is_header_done(); }));
  client->link->stall();
  serving.drain();
  serving.cluster.run_for(milliseconds(200));
  ASSERT_FALSE(download.ended->has_value());

  const std::weak_ptr<dannan::http::Server> left = serving.operations;
  serving.on_io([&] {
    serving.operations->stop();
    serving.operations_listener.stop();
  });
  serving.operations.reset();
  EXPECT_TRUE(left.expired()) << "the drain holds it";

  client->link->resume();
  EXPECT_TRUE(serving.finish(download));
  serving.cluster.run_for(milliseconds(200));
  EXPECT_EQ(serving.drained, 0);
}

TEST(ServeDrain, WithNothingInFlightItEndsAtOnce) {
  Draining serving;
  serving.drain();
  EXPECT_TRUE(serving.cluster.until([&] { return serving.drained == 1; }, std::chrono::seconds(5)));
}
