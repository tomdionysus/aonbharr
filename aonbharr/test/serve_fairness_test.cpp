//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// Law 2's second clause (docs/principles-and-laws.md) and the specification's P3.6, over connections
// held in memory on a stepped clock: a slow reader and a large upload leave another client's first
// byte within its bound.

#include <gtest/gtest.h>

#include <boost/asio/ip/address.hpp>
#include <chrono>
#include <string>

#include "aonbharr/test/fixtures/uploading.h"

namespace {

using namespace aonbharr::serve::test;
using std::chrono::milliseconds;

// Far past what an idle server takes, far short of any deadline a starved client would meet.
constexpr milliseconds first_byte_bound{1000};

dannan::listen::MemoryOptions from(const char* address, size_t capacity = 256 * 1024) {
  dannan::listen::MemoryOptions out;
  out.client_address = {boost::asio::ip::make_address(address), 40000};
  out.capacity = capacity;
  return out;
}

const std::string get_large = "GET /large HTTP/1.1\r\nHost: acme.org\r\n\r\n";
const std::string get_small = "GET /small HTTP/1.1\r\nHost: acme.org\r\n\r\n";

}  // namespace

TEST(ServeFairness, ASlowReaderAndALargeUploadDoNotDelayAnotherClientsFirstByte) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  ASSERT_EQ(serving.upload("/large", std::string(500'000, 'a')).result_int(), 201u);
  ASSERT_EQ(serving.upload("/small", "small").result_int(), 201u);

  const auto slow = serving.connect(from("192.0.2.1", 4096));
  const auto download = serving.begin(slow, get_large);
  ASSERT_TRUE(serving.cluster.until([&] { return download.parser->is_header_done(); }));
  slow->link->stall();
  const auto sender = serving.connect(from("192.0.2.2"));
  const auto upload = serving.begin(sender, Uploading::head("/huge", 500'000) + std::string(250'000, 'b'));
  ASSERT_TRUE(serving.cluster.until([&] { return serving.spool->used() != 0; }));

  const auto other = serving.begin(serving.connect(from("192.0.2.3")), get_small);
  EXPECT_TRUE(serving.cluster.until([&] { return other.parser->is_header_done(); }, first_byte_bound));
  const auto got = serving.finish(other);
  ASSERT_TRUE(got);
  EXPECT_EQ(got->body(), "small");
  EXPECT_FALSE(download.ended->has_value());
  EXPECT_FALSE(upload.ended->has_value());
  slow->link->sever();
  sender->link->sever();
}

// A download broken off gives its place back, so that no number of them takes the server from the
// clients that come after.
TEST(ServeFairness, BrokenOffDownloadsDoNotUseUpTheServer) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  ASSERT_EQ(serving.upload("/large", std::string(40'000, 'a')).result_int(), 201u);
  ASSERT_EQ(serving.upload("/small", "small").result_int(), 201u);

  for (size_t i = 0; i < dannan::http::ServerOptions{}.in_flight + 10; ++i) {
    const auto client = serving.connect(from("192.0.2.1", 300));
    const auto download = serving.begin(client, get_large);
    ASSERT_TRUE(serving.cluster.until([&] { return download.parser->is_header_done(); })) << i;
    ASSERT_EQ(download.parser->get().result_int(), 200u) << "after " << i << " broken off";
    client->link->sever();
    ASSERT_TRUE(serving.cluster.until([&] { return download.ended->has_value(); })) << i;
    ASSERT_TRUE(**download.ended) << "it ended before it was broken off";
  }
  EXPECT_TRUE(serving.cluster.until([&] { return serving.server->in_flight() == 0; })) << serving.server->in_flight() << " still counted";
  const auto got = serving.exchange(serving.connect(from("192.0.2.3")), get_small);
  ASSERT_TRUE(got);
  EXPECT_EQ(got->result_int(), 200u);
}
