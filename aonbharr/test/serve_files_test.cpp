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

#include <algorithm>
#include <boost/asio/post.hpp>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/serve/files.h"
#include "aonbharr/test/fixtures/serving.h"
#include "dannan/encoding/base.h"
#include "dannan/http/server.h"

namespace {

using namespace aonbharr::names;
using namespace aonbharr::names::test;
using namespace aonbharr::serve::test;
using aonbharr::serve::Files;
using aonbharr::serve::FilesOptions;
using aonbharr::serve::ObjectRead;
using aonbharr::serve::ReadAnswer;
using dannan::status::LogLevel;

// The store's reads until a test says what every read is to come to.
class SaidReads : public aonbharr::serve::ObjectReads {
 public:
  explicit SaidReads(dagda::Context& store) : _store(store) {}
  void read(const dagda::store::ObjectId& id, std::chrono::milliseconds deadline, boost::asio::any_io_executor executor,
            std::function<void(ObjectRead)> done) override {
    if (!said) return _store.read(id, deadline, std::move(executor), std::move(done));
    boost::asio::post(executor, [done = std::move(done), said = *said] { done(said); });
  }

  std::optional<ObjectRead> said;

 private:
  aonbharr::serve::StoreReads _store;
};

// The files of a cluster's namespace behind a real HTTP server.
class Serving : public HttpServing {
 public:
  explicit Serving(std::shared_ptr<const Tenants> given = tenants({{"acme", 10}}), FilesOptions options = {}, size_t size = 1,
                   size_t replicas = default_replicas)
      : HttpServing(std::move(given), size, {}, replicas) {
    reads = std::make_unique<SaidReads>(cluster.stores.api(0));
    files = std::make_unique<Files>(
        *reads, *cluster.names, [this] { return current; }, cluster.world.io.get_executor(), dannan::status::ScopedLogger(log, "aonbharr.serve"), options);
    dannan::http::Router router;
    files->add_routes(router);
    start(std::move(router));
  }
  ~Serving() {
    shut();
    files->stop();
  }

  std::unique_ptr<SaidReads> reads;
  std::unique_ptr<Files> files;
};

std::string etag_of(const Entry& entry) { return "\"" + dannan::encoding::hex(entry.content.id) + "\""; }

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

// RFC 9110 15.5.15: as nginx answers a request line past one of large_client_header_buffers, 8 KiB by
// default and the operator's to set, a target past the line is 414, its query counted.
TEST(ServeFiles, ATargetPastTheHeaderLineIs414) {
  Serving serving;
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  EXPECT_EQ(serving.get("/" + std::string(8191, 'a')).result_int(), 404u);
  EXPECT_EQ(serving.get("/" + std::string(8192, 'a')).result_int(), 414u);
  EXPECT_EQ(serving.get("/a?" + std::string(8190, 'q')).result_int(), 414u);

  FilesOptions options;
  options.line_bytes = 100;
  Serving narrow(tenants({{"acme", 10}}), options);
  ASSERT_TRUE(narrow.cluster.serves("acme")) << narrow.cluster.describe("acme");
  EXPECT_EQ(narrow.get("/" + std::string(99, 'a')).result_int(), 404u);
  EXPECT_EQ(narrow.get("/" + std::string(100, 'a')).result_int(), 414u);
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
    EXPECT_EQ(field(got, Field::www_authenticate), "Bearer realm=\"aonbharr\"") << method;  // RFC 6750 3: a parameter at least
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

// "A single-page app", "The fallback": a 200 with the file's own fields, whatever the path was.
TEST(ServeFiles, APathWithNoFileIsTheFallbackWithItsOwnFields) {
  auto given = std::make_shared<Tenants>(*tenants({{"acme", 10}}));
  given->records.at("acme").fallback = "/index.html";
  given->records.at("acme").fallback_except = {"/assets/"};
  Serving serving(given);
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  auto app = serving.cluster.entry("the app");
  app.media_type = "text/html";
  app.cache.no_cache = true;
  serving.put("/index.html", app);
  for (const std::string method : {"GET", "HEAD"}) {
    const auto got = serving.ask(method, "/users/j.smith?tab=2");
    EXPECT_EQ(got.result_int(), 200u) << method;
    EXPECT_EQ(got.body(), method == "GET" ? "the app" : "") << method;
    EXPECT_EQ(field(got, Field::content_type), "text/html") << method;
    EXPECT_EQ(field(got, Field::cache_control), "no-cache") << method;
    EXPECT_EQ(field(got, Field::etag), etag_of(app)) << method;
  }
  EXPECT_EQ(serving.get("/assets/gone.js").result_int(), 404u);
}

// "A single-page app", "The headers": on every answer once the Host has named the tenant, and on
// none before.
TEST(ServeFiles, TheTenantsHeadersAreOnEveryAnswerOfItsOwn) {
  auto given = std::make_shared<Tenants>(*tenants({{"acme", 10}, {"other", 10}}));
  given->records.at("acme").headers = {{"content-security-policy", "default-src 'self'"}, {"x-content-type-options", "nosniff"}, {"x-robots-tag", "noindex"}};
  Serving serving(given, {}, 2);
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  ASSERT_TRUE(serving.cluster.serves("other")) << serving.cluster.describe("other");
  const auto space = serving.cluster.open(1, "acme");
  serving.cluster.commit(1, space, {RegisterOp::put("/garbage", bytes("garbage"))});
  ASSERT_TRUE(serving.cluster.counts("acme", 1)) << serving.cluster.describe("acme");
  serving.put("/a", serving.cluster.entry("here"));
  serving.put("/docs/index.html", serving.cluster.entry("the docs"));
  auto secret = serving.cluster.entry("the secret");
  secret.access = Access::authorised;
  serving.put("/private", secret);

  const auto carries = [&](const Answer& got, unsigned status, const std::string& what) {
    EXPECT_EQ(got.result_int(), status) << what;
    EXPECT_EQ(std::string(got["Content-Security-Policy"]), "default-src 'self'") << what;
    EXPECT_EQ(std::string(got["X-Content-Type-Options"]), "nosniff") << what;
    EXPECT_EQ(std::string(got["X-Robots-Tag"]), "noindex") << what << ": a header by a name of the tenant's own";
  };
  carries(serving.get("/a"), 200, "a file");
  carries(serving.ask("HEAD", "/a"), 200, "its head");
  carries(serving.get("/docs"), 301, "a directory");
  carries(serving.get("/private"), 401, "a file not for everyone");
  carries(serving.get("/nothing"), 404, "nothing");
  carries(serving.get("/garbage"), 500, "no entry");

  EXPECT_EQ(serving.ask("GET", "/a", "other.org").count("Content-Security-Policy"), 0u);
  EXPECT_EQ(serving.ask("GET", "/a", "nobody.org").count("Content-Security-Policy"), 0u);

  serving.cluster.names->stop();
  carries(serving.get("/a"), 503, "a lookup not answered");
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

// "Reads, writes and bounds": a read asks no majority. A member that has lost its peers answers as it did
// before, with the tenant's headers and the fallback, from what it holds.
TEST(ServeFiles, AMemberCutOffFromItsPeersAnswersAsBefore) {
  auto given = std::make_shared<Tenants>(*tenants({{"acme", 10}}));
  given->records.at("acme").headers = {{"content-security-policy", "default-src 'self'"}};
  given->records.at("acme").fallback = "/index.html";
  Serving serving(given, {}, 3);
  auto& cluster = serving.cluster;
  ASSERT_TRUE(cluster.serves("acme")) << cluster.describe("acme");
  auto app = cluster.entry("the app");
  app.cache.no_cache = true;
  serving.put("/index.html", app);
  // Written by another member: three copies of three members put one here.
  const auto script = cluster.entry("the script", 1);
  serving.put("/assets/a.js", script);
  ASSERT_TRUE(cluster.until([&] { return cluster.stores.api(0).objects().has(id_of(script.content)); }));

  const std::vector<std::pair<std::string, std::string>> asked = {
      {"GET", "/"}, {"HEAD", "/"}, {"GET", "/assets/a.js"}, {"HEAD", "/assets/a.js"}, {"GET", "/users/7"}};
  std::vector<Answer> before;
  for (const auto& [method, path] : asked) {
    before.push_back(serving.ask(method, path));
    ASSERT_EQ(before.back().result_int(), 200u) << method << " " << path;
  }

  cluster.nodes.network().partition({{0}, {1, 2}});
  ASSERT_TRUE(cluster.comes_to_see_no_peer(0));
  for (size_t i = 0; i < asked.size(); ++i) {
    const auto what = asked[i].first + " " + asked[i].second;
    const auto got = serving.ask(asked[i].first, asked[i].second);
    EXPECT_EQ(got.result_int(), 200u) << what;
    EXPECT_EQ(got.body(), before[i].body()) << what;
    EXPECT_EQ(std::string(got["Content-Security-Policy"]), "default-src 'self'") << what;
    for (const auto name : {Field::content_type, Field::content_length, Field::etag, Field::cache_control})
      EXPECT_EQ(field(got, name), field(before[i], name)) << what << ": " << http::to_string(name);
  }
}

// A file's bytes are on three members of four. The fourth, alone, says to ask again, never that there is no
// such file, and gives it once one peer is back.
TEST(ServeFiles, AFileWhoseBytesNoMemberInReachHoldsIs503UntilOneIsBack) {
  Serving serving(tenants({{"acme", 100}}), {}, 4);
  auto& cluster = serving.cluster;
  ASSERT_TRUE(cluster.serves("acme")) << cluster.describe("acme");
  const auto holders = [&](const Entry& entry) {
    size_t count = 0;
    for (size_t node = 0; node < 4; ++node) count += cluster.stores.api(node).objects().has(id_of(entry.content));
    return count;
  };
  std::string text;
  for (size_t i = 0; i < 64 && text.empty(); ++i) {
    const auto tried = "file " + std::to_string(i);
    const auto entry = cluster.entry(tried, 1);
    ASSERT_TRUE(cluster.until([&] { return holders(entry) >= 3; })) << tried;
    if (cluster.stores.api(0).objects().has(id_of(entry.content))) continue;
    serving.put("/elsewhere", entry);
    text = tried;
  }
  ASSERT_FALSE(text.empty()) << "every file was placed here, so this proves nothing";

  cluster.nodes.network().partition({{0}, {1, 2, 3}});
  ASSERT_TRUE(cluster.comes_to_see_no_peer(0));
  const auto got = serving.get("/elsewhere");
  EXPECT_EQ(got.result_int(), 503u);
  EXPECT_EQ(field(got, Field::retry_after), "1");

  // One peer holding it is enough: of the three others, every one does.
  cluster.nodes.network().heal();
  cluster.nodes.network().partition({{0, 1}, {2, 3}});
  ASSERT_TRUE(cluster.until([&] { return !cluster.sees_no_peer(0); }));
  EXPECT_TRUE(cluster.until([&] { return serving.get("/elsewhere").body() == text; }));
}

// The cluster design, answers to a read: `named_and_gone` is final, and its path still names a file. So it is
// neither 404 nor a 503 that asks the client to come back, and the operator is told which.
TEST(ServeFiles, AFileNobodyHoldsAnyMoreIsA500AndIsLoggedAsAnError) {
  Serving serving;
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  serving.put("/lost", serving.cluster.entry("lost"));
  serving.reads->said = ObjectRead{ReadAnswer::named_and_gone, nullptr, "every holder has answered"};

  const auto got = serving.get("/lost");
  EXPECT_EQ(got.result_int(), 500u);
  EXPECT_EQ(got.count(Field::retry_after), 0u);
  EXPECT_EQ(got.body().find("holder"), std::string::npos) << "the client is not told of the members";
  EXPECT_EQ(serving.log->count(LogLevel::error, "/lost"), 1u) << serving.log->text();
}

TEST(ServeFiles, AFileWhoseCopiesAreOutOfReachIsA503AndMayComeBack) {
  Serving serving;
  ASSERT_TRUE(serving.cluster.serves("acme")) << serving.cluster.describe("acme");
  serving.put("/away", serving.cluster.entry("away"));
  for (const auto answer : {ReadAnswer::copies_unreachable, ReadAnswer::unavailable}) {
    serving.reads->said = ObjectRead{answer, nullptr, "not now"};
    const auto got = serving.get("/away");
    EXPECT_EQ(got.result_int(), 503u);
    EXPECT_EQ(field(got, Field::retry_after), "1");
  }
  serving.reads->said.reset();
  EXPECT_EQ(serving.get("/away").body(), "away");
}

// storage.data.replicas at the number of members: every member holds every file, so one left alone lacks none.
TEST(ServeFiles, WithACopyOnEveryMemberOneCutOffServesEveryFile) {
  Serving serving(tenants({{"acme", 100}}), {}, 4, 4);
  auto& cluster = serving.cluster;
  ASSERT_TRUE(cluster.serves("acme")) << cluster.describe("acme");
  // At three copies of four members each file would be missing from one.
  std::vector<Entry> written;
  for (size_t i = 0; i < 8; ++i) {
    written.push_back(cluster.entry("file " + std::to_string(i), 1 + i % 3));
    serving.put("/" + std::to_string(i), written.back());
  }
  const auto everywhere = [&] {
    for (const auto& entry : written)
      for (size_t node = 0; node < 4; ++node)
        if (!cluster.stores.api(node).objects().has(id_of(entry.content))) return false;
    return true;
  };
  ASSERT_TRUE(cluster.until(everywhere));

  cluster.nodes.network().partition({{0}, {1, 2, 3}});
  ASSERT_TRUE(cluster.comes_to_see_no_peer(0));
  for (size_t i = 0; i < written.size(); ++i) {
    const auto got = serving.get("/" + std::to_string(i));
    EXPECT_EQ(got.result_int(), 200u) << i;
    EXPECT_EQ(got.body(), "file " + std::to_string(i));
  }
}

TEST(ServeFiles, RefusesOptionsOutOfBounds) {
  PathsCluster cluster;
  aonbharr::serve::StoreReads reads(cluster.stores.api(0));
  const auto make = [&](FilesOptions options) {
    Files files(
        reads, *cluster.names, [] { return std::shared_ptr<const Tenants>(); }, cluster.world.io.get_executor(),
        dannan::status::ScopedLogger(std::make_shared<dannan::status::NullSink>(), "aonbharr.serve"), options);
  };
  FilesOptions options;
  EXPECT_NO_THROW(make(options));
  options.piece_bytes = 0;
  EXPECT_THROW(make(options), std::invalid_argument);
  options = {};
  options.read_deadline = std::chrono::milliseconds(0);
  EXPECT_THROW(make(options), std::invalid_argument);
  options = {};
  options.line_bytes = 0;
  EXPECT_THROW(make(options), std::invalid_argument);
}
