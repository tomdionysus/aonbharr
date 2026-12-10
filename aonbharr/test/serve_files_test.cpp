//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// GET and HEAD of whole entries, over an HTTP connection held in memory, against the specification's
// 5.3 and the note TODO/2026-12-07-namespace-and-entries.md ("Reads, writes and bounds", "Serving
// an entry"). RFC 9110: 7.2 and 15.5.20 (the Host, and 421 for one not served here), 8.3, 8.6 and
// 8.8.3 (Content-Type, Content-Length, a strong ETag), 9.3.1 and 9.3.2 (GET, and HEAD's same fields
// with no content), 10.2.2 and 15.4.2 (Location and 301), 10.2.3 and 15.6.4 (Retry-After and 503),
// 11.6.1 and 15.5.2 (WWW-Authenticate with a 401). RFC 9111 5.2.2 (Cache-Control). RFC 9112 3.2 (400
// for a Host missing or repeated) and 9.3 (the connection kept).

#include <gtest/gtest.h>

#include <boost/asio/buffer.hpp>
#include <boost/asio/write.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/http.hpp>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/serve/files.h"
#include "aonbharr/test/fixtures/paths_cluster.h"
#include "dannan/encoding/base.h"
#include "dannan/http/server.h"
#include "dannan/listen/listener.h"
#include "dannan/test/fixtures/recording_sink.h"

namespace {

using namespace aonbharr::names;
using namespace aonbharr::names::test;
using aonbharr::serve::Files;
using aonbharr::serve::FilesOptions;
using dannan::status::LogLevel;
namespace http = boost::beast::http;
using Answer = http::response<http::string_body>;
using Field = http::field;

// One client's connection, read and written on the world's io.
struct Client {
  std::unique_ptr<dannan::listen::Carrier> carrier;
  std::shared_ptr<dannan::listen::MemoryLink> link;
  boost::beast::flat_buffer buffer;
};

// The files of a cluster's namespace behind a real HTTP server.
class Serving {
 public:
  explicit Serving(std::shared_ptr<const Tenants> given = tenants({{"acme", 10}}), FilesOptions options = {}, size_t size = 1)
      : cluster(size), current(std::move(given)), listener(cluster.world.io, config(), &cluster.time) {
    if (current) cluster.names->follow(current);
    files = std::make_unique<Files>(
        cluster.stores.api(0), *cluster.names, [this] { return current; }, cluster.world.io.get_executor(), dannan::status::ScopedLogger(log, "aonbharr.serve"),
        options);
    dannan::http::Router router;
    files->add_routes(router);
    dannan::http::ServerOptions bounds;
    bounds.time = &cluster.time;
    server =
        std::make_unique<dannan::http::Server>(cluster.world.io.get_executor(), bounds, std::move(router), nullptr, dannan::status::ScopedLogger(log, "http"));
    server->serve(listener);
  }
  ~Serving() {
    auto stopped = std::make_shared<bool>(false);
    server->stop([stopped] { *stopped = true; });
    EXPECT_TRUE(cluster.until([&] { return *stopped; })) << "the server never stopped";
    files->stop();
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
  // Sends `head` as it is and reads one answer, none if the connection ended before it was whole.
  std::optional<Answer> exchange(const std::shared_ptr<Client>& client, const std::string& head) {
    const auto sent = std::make_shared<std::string>(head);
    boost::asio::async_write(*client->carrier, boost::asio::buffer(*sent), [client, sent](boost::system::error_code, size_t) {});
    auto parser = std::make_shared<http::response_parser<http::string_body>>();
    parser->body_limit(boost::none);
    if (head.starts_with("HEAD ")) parser->skip(true);
    auto ended = std::make_shared<std::optional<boost::system::error_code>>();
    http::async_read(*client->carrier, client->buffer, *parser, [client, parser, ended](boost::system::error_code error, size_t) { *ended = error; });
    EXPECT_TRUE(cluster.until([&] { return ended->has_value(); })) << "no answer to " << head;
    if (!*ended || **ended) return std::nullopt;
    return parser->release();
  }
  // One request on a connection of its own.
  Answer ask(const std::string& method, const std::string& target, const std::string& host = "acme.org") {
    const auto got = exchange(connect(), method + " " + target + " HTTP/1.1\r\nHost: " + host + "\r\n\r\n");
    EXPECT_TRUE(got) << method << " " << target;
    return got.value_or(Answer{});
  }
  Answer get(const std::string& target) { return ask("GET", target); }

  void put(const std::string& path, const Entry& entry) {
    const auto written = cluster.put("acme", path, entry);
    ASSERT_EQ(written.outcome, WriteOutcome::committed) << written.why;
  }

  PathsCluster cluster;
  std::shared_ptr<dannan::test::RecordingSink> log = std::make_shared<dannan::test::RecordingSink>();
  std::shared_ptr<const Tenants> current;
  dannan::listen::StreamListener listener;
  std::unique_ptr<Files> files;
  std::unique_ptr<dannan::http::Server> server;
};

std::string etag_of(const Entry& entry) { return "\"" + dannan::encoding::hex(entry.content.id) + "\""; }

std::string field(const Answer& answer, Field name) { return std::string(answer[name]); }

}  // namespace

TEST(ServeFiles, AGetIsTheWholeEntryWithItsFields) {
  Serving serving;
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  auto entry = serving.cluster.entry("hello, world");
  entry.media_type = "text/html; charset=utf-8";
  serving.put("/a.html", entry);

  const auto got = serving.get("/a.html");
  EXPECT_EQ(got.result_int(), 200u);
  EXPECT_EQ(got.body(), "hello, world");
  EXPECT_EQ(field(got, Field::content_type), "text/html; charset=utf-8");
  EXPECT_EQ(field(got, Field::content_length), "12");
  EXPECT_EQ(field(got, Field::etag), etag_of(entry));
  EXPECT_EQ(got.count(Field::transfer_encoding), 0u);
  EXPECT_EQ(got.count(Field::cache_control), 0u) << "neither the entry nor the tenant asked for one";
}

TEST(ServeFiles, AHeadHasTheGetsFieldsAndNoContentAndKeepsTheConnection) {
  Serving serving;
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  serving.put("/a.txt", serving.cluster.entry("hello"));

  const auto got = serving.get("/a.txt");
  const auto client = serving.connect();
  const auto headed = serving.exchange(client, "HEAD /a.txt HTTP/1.1\r\nHost: acme.org\r\n\r\n");
  ASSERT_TRUE(headed);
  EXPECT_EQ(headed->result_int(), 200u);
  for (const auto name : {Field::content_type, Field::content_length, Field::etag}) {
    EXPECT_EQ(headed->count(name), 1u) << http::to_string(name);
    EXPECT_EQ(field(*headed, name), field(got, name)) << http::to_string(name);
  }
  // Nothing followed the head: the next answer on the connection is read where it ended.
  const auto next = serving.exchange(client, "GET /a.txt HTTP/1.1\r\nHost: acme.org\r\n\r\n");
  ASSERT_TRUE(next);
  EXPECT_EQ(next->result_int(), 200u);
  EXPECT_EQ(next->body(), "hello");
}

TEST(ServeFiles, AnEntryLongerThanAPieceArrivesWhole) {
  FilesOptions options;
  options.piece_bytes = 1000;
  Serving serving(tenants({{"acme", 10}}), options);
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  std::string text;
  for (size_t i = 0; text.size() < 10'500; ++i) text += std::to_string(i) + ",";
  text.resize(10'500);
  serving.put("/long", serving.cluster.entry(text));
  serving.put("/exact", serving.cluster.entry(text.substr(0, 2000)));

  // A client slower than the server: the connection holds less than a piece.
  dannan::listen::MemoryOptions narrow;
  narrow.capacity = 300;
  const auto client = serving.connect(narrow);
  const auto got = serving.exchange(client, "GET /long HTTP/1.1\r\nHost: acme.org\r\n\r\n");
  ASSERT_TRUE(got);
  EXPECT_EQ(field(*got, Field::content_length), "10500");
  EXPECT_TRUE(got->body() == text);
  const auto exact = serving.exchange(client, "GET /exact HTTP/1.1\r\nHost: acme.org\r\n\r\n");
  ASSERT_TRUE(exact);
  EXPECT_TRUE(exact->body() == text.substr(0, 2000));
}

TEST(ServeFiles, AnEmptyEntryIsAWholeAnswerOfNoBytes) {
  Serving serving;
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  serving.put("/empty", serving.cluster.entry(""));
  for (const std::string method : {"GET", "HEAD"}) {
    const auto got = serving.ask(method, "/empty");
    EXPECT_EQ(got.result_int(), 200u) << method;
    EXPECT_EQ(field(got, Field::content_length), "0") << method;
    EXPECT_EQ(got.body(), "") << method;
  }
}

TEST(ServeFiles, APathIsServedByItsNormalFormAndTheQueryIsNotPartOfIt) {
  Serving serving;
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  serving.put("/a/b.txt", serving.cluster.entry("one resource"));
  for (const std::string target : {"/a/b.txt", "/a/b.txt?v=2", "/a/b%2Etxt", "/a/%62.txt", "/x/../a/./b.txt"}) {
    const auto got = serving.get(target);
    EXPECT_EQ(got.result_int(), 200u) << target;
    EXPECT_EQ(got.body(), "one resource") << target;
  }
  EXPECT_EQ(serving.get("/A/b.txt").result_int(), 404u);
}

TEST(ServeFiles, ADirectoryIsItsIndexAndWithoutItsSlashIsSentThere) {
  Serving serving;
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  serving.put("/index.html", serving.cluster.entry("the root"));
  serving.put("/docs/index.html", serving.cluster.entry("the docs"));
  EXPECT_EQ(serving.get("/").body(), "the root");
  EXPECT_EQ(serving.get("/docs/").body(), "the docs");

  const auto moved = serving.get("/docs");
  EXPECT_EQ(moved.result_int(), 301u);
  EXPECT_EQ(field(moved, Field::location), "/docs/");
  const auto queried = serving.ask("HEAD", "/x/../docs?a=b&c=%20d");
  EXPECT_EQ(queried.result_int(), 301u);
  EXPECT_EQ(field(queried, Field::location), "/docs/?a=b&c=%20d");
}

TEST(ServeFiles, WhatIsNotThereIs404AndAPathWithNoNormalForm400) {
  Serving serving;
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  EXPECT_EQ(serving.get("/nothing").result_int(), 404u);
  EXPECT_EQ(serving.get("/").result_int(), 404u);
  for (const std::string target : {"/../a", "/a//b", "/a%00b", "/a%0Ab"}) EXPECT_EQ(serving.get(target).result_int(), 400u) << target;
}

TEST(ServeFiles, TheHostNamesTheTenant) {
  Serving serving(tenants({{"acme", 10}, {"other", 10}}));
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  ASSERT_TRUE(serving.cluster.serves("other")) << serving.cluster.describe("other");
  serving.put("/a", serving.cluster.entry("acme's"));
  EXPECT_EQ(serving.ask("GET", "/a", "ACME.org:8443").body(), "acme's");
  EXPECT_EQ(serving.ask("GET", "/a", "other.org").result_int(), 404u);
  EXPECT_EQ(serving.ask("GET", "/a", "nobody.org").result_int(), 421u);
  EXPECT_EQ(serving.ask("GET", "/a", "127.0.0.1").result_int(), 421u);

  const auto none = serving.exchange(serving.connect(), "GET /a HTTP/1.1\r\n\r\n");
  ASSERT_TRUE(none);
  EXPECT_EQ(none->result_int(), 400u);
  const auto two = serving.exchange(serving.connect(), "GET /a HTTP/1.1\r\nHost: acme.org\r\nHost: acme.org\r\n\r\n");
  ASSERT_TRUE(two);
  EXPECT_EQ(two->result_int(), 400u);
}

TEST(ServeFiles, AnEntryNotForEveryoneAsksForAToken) {
  Serving serving;
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  auto entry = serving.cluster.entry("the secret");
  entry.access = Access::authorised;
  serving.put("/private", entry);
  for (const std::string method : {"GET", "HEAD"}) {
    const auto got = serving.ask(method, "/private");
    EXPECT_EQ(got.result_int(), 401u) << method;
    EXPECT_EQ(field(got, Field::www_authenticate), "Bearer") << method;
    EXPECT_EQ(got.count(Field::etag), 0u) << method;
    EXPECT_EQ(got.body().find("the secret"), std::string::npos) << method;
  }
}

TEST(ServeFiles, CacheControlIsTheEntrysOrTheTenantsItInherits) {
  auto with_policy = std::make_shared<Tenants>(*tenants({{"acme", 10}}));
  with_policy->records.at("acme").cache.max_age = 60;
  Serving serving(with_policy);
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  auto entry = serving.cluster.entry("cached");

  struct Case {
    CachePolicy policy;
    std::string field;
  };
  std::vector<Case> cases(5);
  cases[0].policy.inherit = true;
  cases[0].field = "max-age=60";
  cases[1].policy.no_store = true;
  cases[1].field = "no-store";
  cases[2].policy.no_cache = true;
  cases[2].field = "no-cache";
  cases[3].policy.immutable = true;
  cases[3].policy.max_age = 31536000;
  cases[3].field = "immutable, max-age=31536000";
  cases[4].policy.max_age = 0;
  cases[4].field = "max-age=0";
  for (const auto& one : cases) {
    entry.cache = one.policy;
    serving.put("/a", entry);
    EXPECT_EQ(field(serving.get("/a"), Field::cache_control), one.field);
    EXPECT_EQ(field(serving.ask("HEAD", "/a"), Field::cache_control), one.field);
  }
  entry.cache = CachePolicy{};
  serving.put("/a", entry);
  EXPECT_EQ(serving.get("/a").count(Field::cache_control), 0u);
}

TEST(ServeFiles, WhatCannotBeAnsweredYetIs503AndSaysWhenToAskAgain) {
  Serving serving(nullptr);
  const auto unavailable = [&](const std::string& when) {
    const auto got = serving.get("/a");
    EXPECT_EQ(got.result_int(), 503u) << when;
    EXPECT_EQ(field(got, Field::retry_after), "1") << when;
  };
  unavailable("before the tenants are loaded");

  // Loaded, and the namespace not told of them: the tenant's paths are not open on this node.
  serving.current = tenants({{"acme", 10}});
  unavailable("before the tenant's paths are open");

  serving.cluster.names->follow(serving.current);
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  serving.put("/a", serving.cluster.entry("here"));
  EXPECT_EQ(serving.get("/a").body(), "here");

  serving.files->stop();
  unavailable("once stopped");
}

TEST(ServeFiles, ARegisterThatIsNotAnEntryIsA500AndLogged) {
  Serving serving(tenants({{"acme", 10}}), {}, 2);
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  const auto space = serving.cluster.open(1, "acme");
  serving.cluster.commit(1, space, {RegisterOp::put("/garbage", bytes("garbage"))});
  ASSERT_TRUE(serving.cluster.counts("acme", 1)) << serving.cluster.describe("acme");
  EXPECT_EQ(serving.get("/garbage").result_int(), 500u);
  EXPECT_EQ(serving.log->count(LogLevel::error, "/garbage"), 1u) << serving.log->text();
}

TEST(ServeFiles, AnObjectOfAnotherLengthIsNeverServedAsTheEntry) {
  Serving serving;
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  auto entry = serving.cluster.entry("five!");
  entry.content.length = 50;
  serving.put("/wrong", entry);
  const auto got = serving.get("/wrong");
  EXPECT_EQ(got.result_int(), 500u);
  EXPECT_EQ(got.body().find("five!"), std::string::npos);
  EXPECT_EQ(serving.log->count(LogLevel::error, "/wrong"), 1u) << serving.log->text();

  // A HEAD reads no object: it answers from the entry.
  EXPECT_EQ(field(serving.ask("HEAD", "/wrong"), Field::content_length), "50");
}

TEST(ServeFiles, AnObjectNothingPresentCanGiveIsA503AndLogged) {
  Serving serving;
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  serving.put("/lost", serving.cluster.entry("soon gone"));
  // The store's one copy goes from its disk.
  const auto data = serving.cluster.stores.state(0).parent_path() / "data";
  std::vector<std::filesystem::path> held;
  for (const auto& item : std::filesystem::recursive_directory_iterator(data))
    if (item.is_regular_file()) held.push_back(item.path());
  ASSERT_FALSE(held.empty());
  for (const auto& path : held) std::filesystem::remove(path);

  const auto got = serving.get("/lost");
  EXPECT_EQ(got.result_int(), 503u);
  EXPECT_EQ(field(got, Field::retry_after), "1");
  EXPECT_EQ(serving.log->count(LogLevel::warn, "/lost"), 1u) << serving.log->text();
  EXPECT_EQ(serving.ask("HEAD", "/lost").result_int(), 200u);
}

TEST(ServeFiles, RefusesOptionsOutOfBounds) {
  PathsCluster cluster;
  const auto make = [&](FilesOptions options) {
    Files files(
        cluster.stores.api(0), *cluster.names, [] { return std::shared_ptr<const Tenants>(); }, cluster.world.io.get_executor(),
        dannan::status::ScopedLogger(dannan::status::null_sink(), "aonbharr.serve"), options);
  };
  FilesOptions options;
  EXPECT_NO_THROW(make(options));
  options.piece_bytes = 0;
  EXPECT_THROW(make(options), std::invalid_argument);
  options = {};
  options.read_deadline = std::chrono::milliseconds(0);
  EXPECT_THROW(make(options), std::invalid_argument);
}
