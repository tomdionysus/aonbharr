//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Handlers behind a real HTTP server of Dannan's, over connections held in memory, on the simulated
// cluster of paths_cluster.h: what the tests of everything that answers a request stand on.

#include <gtest/gtest.h>

#include <boost/asio/buffer.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/write.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/http.hpp>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "aonbharr/test/fixtures/paths_cluster.h"
#include "dannan/http/server.h"
#include "dannan/listen/listener.h"
#include "dannan/test/fixtures/recording_sink.h"

namespace aonbharr::serve::test {

namespace http = boost::beast::http;
using Answer = http::response<http::string_body>;
using Field = http::field;

// One client's connection, read and written on the world's io.
struct Client {
  std::unique_ptr<dannan::listen::Carrier> carrier;
  std::shared_ptr<dannan::listen::MemoryLink> link;
  boost::beast::flat_buffer buffer;
};

// The server, and what stands under every handler. A test's own fixture derives from it, calls
// start() with its routes, and shut() before it stops the handlers.
class HttpServing {
 public:
  HttpServing(std::shared_ptr<const names::Tenants> given, size_t size, names::NamespaceOptions options = {}, size_t replicas = names::test::default_replicas,
              std::chrono::milliseconds dead_after = names::test::soon_dropped)
      : cluster(size, options, dead_after, replicas), current(std::move(given)), listener(cluster.world.io, config(), &cluster.time) {
    if (current) cluster.names->follow(current);
  }
  void start(dannan::http::Router router, std::function<dannan::http::Response(dannan::http::Status, const std::string&)> error_body = {}) {
    dannan::http::ServerOptions bounds;
    bounds.time = &cluster.time;
    bounds.error_body = std::move(error_body);
    server =
        std::make_unique<dannan::http::Server>(cluster.world.io.get_executor(), bounds, std::move(router), nullptr, dannan::status::ScopedLogger(log, "http"));
    server->serve(listener);
  }
  // Runs `act` on the io context, as a program's signal handler stops a server: from outside, the
  // listener waits up to its stop_wait for the acceptor's close, which here nothing else runs.
  void on_io(std::function<void()> act) {
    auto ran = std::make_shared<bool>(false);
    boost::asio::post(cluster.world.io, [act = std::move(act), ran] {
      act();
      *ran = true;
    });
    EXPECT_TRUE(cluster.until([&] { return *ran; }));
  }
  void shut() {
    auto stopped = std::make_shared<bool>(false);
    on_io([this, stopped] { server->stop([stopped] { *stopped = true; }); });
    EXPECT_TRUE(cluster.until([&] { return *stopped; })) << "the server never stopped";
    // Past every route's idle bound, so that a test that has failed leaves no connection to outlive it.
    if (!*stopped) cluster.time.advance(std::chrono::minutes(5));
    cluster.until([&] { return *stopped; });
  }

  static dannan::listen::ListenerConfig config() {
    dannan::listen::ListenerConfig out;
    out.name = "files";
    out.host = "127.0.0.1";
    return out;
  }

  std::shared_ptr<Client> connect(dannan::listen::MemoryOptions options = {}) {
    auto made = listener.inject(cluster.world.io.get_executor(), options);
    auto client = std::make_shared<Client>();
    client->carrier = std::move(made.client);
    client->link = std::move(made.link);
    return client;
  }
  // An answer being read; `ended` is set when it is whole or the connection ended first.
  struct Reading {
    std::shared_ptr<http::response_parser<http::string_body>> parser = std::make_shared<http::response_parser<http::string_body>>();
    std::shared_ptr<std::optional<boost::system::error_code>> ended = std::make_shared<std::optional<boost::system::error_code>>();
  };
  // Sends `text` as it is and begins to read one answer.
  Reading begin(const std::shared_ptr<Client>& client, const std::string& text) {
    const auto sent = std::make_shared<std::string>(text);
    boost::asio::async_write(*client->carrier, boost::asio::buffer(*sent), [client, sent](boost::system::error_code, size_t) {});
    Reading out;
    out.parser->body_limit(boost::none);
    if (text.starts_with("HEAD ")) out.parser->skip(true);
    http::async_read(*client->carrier, client->buffer, *out.parser, [client, out](boost::system::error_code error, size_t) { *out.ended = error; });
    return out;
  }
  // The answer, none if the connection ended before it was whole.
  std::optional<Answer> finish(const Reading& reading) {
    EXPECT_TRUE(cluster.until([&] { return reading.ended->has_value(); })) << "no answer";
    if (!*reading.ended || **reading.ended) return std::nullopt;
    return reading.parser->release();
  }
  std::optional<Answer> exchange(const std::shared_ptr<Client>& client, const std::string& text) { return finish(begin(client, text)); }
  // One request on a connection of its own.
  Answer ask(const std::string& method, const std::string& target, const std::string& host = "acme.org") {
    const auto got = exchange(connect(), method + " " + target + " HTTP/1.1\r\nHost: " + host + "\r\n\r\n");
    EXPECT_TRUE(got) << method << " " << target;
    return got.value_or(Answer{});
  }
  Answer get(const std::string& target) { return ask("GET", target); }

  void put(const std::string& path, const names::Entry& entry) {
    const auto written = cluster.put("acme", path, entry);
    ASSERT_EQ(written.outcome, names::WriteOutcome::committed) << written.why;
  }

  names::test::PathsCluster cluster;
  std::shared_ptr<dannan::test::RecordingSink> log = std::make_shared<dannan::test::RecordingSink>();
  std::shared_ptr<const names::Tenants> current;
  dannan::listen::StreamListener listener;
  std::unique_ptr<dannan::http::Server> server;
};

inline std::string field(const Answer& answer, Field name) { return std::string(answer[name]); }

}  // namespace aonbharr::serve::test
