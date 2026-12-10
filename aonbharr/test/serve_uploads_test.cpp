//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// PUT and DELETE of whole entries, over an HTTP connection held in memory, against the
// specification's 5.4 and the note TODO/2026-12-07-namespace-and-entries.md ("Upload", "The PUT",
// "Delete"): nothing acknowledged before it is as durable as the tenant asks, and whatever can
// refuse an upload refusing it before its body is read. RFC 9110: 9.3.4 and 9.3.5 (PUT, its 201 and
// 200, and DELETE), 10.1.1 (Expect), 13.1 (the conditional fields), 14.5 (Content-Range in a PUT),
// 15.5.12, 15.5.14 and 15.5.16 (411, 413, 415). RFC 9530 2 (Content-Digest). RFC 6750 3 (the
// challenge). RFC 6585 4 (429).

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/serve/files.h"
#include "aonbharr/serve/spool.h"
#include "aonbharr/serve/upload_key.h"
#include "aonbharr/serve/uploads.h"
#include "aonbharr/test/fixtures/serving.h"
#include "dannan/encoding/base.h"
#include "dannan/identity/crypto.h"
#include "dannan/json/json.h"
#include "dannan/sched/class_gate.h"
#include "dannan/sched/worker_pool.h"
#include "dannan/test/fixtures/sim/disk.h"

namespace {

using namespace aonbharr::names;
using namespace aonbharr::names::test;
using namespace aonbharr::serve::test;
using namespace aonbharr::serve;
using std::chrono::milliseconds;
namespace sim = dannan::test::sim;
namespace json = dannan::json;

std::vector<uint8_t> secret_bytes(uint8_t fill) { return std::vector<uint8_t>(upload_secret_bytes, fill); }
std::string bearer(const std::string& id, uint8_t fill) {
  return "Authorization: Bearer " + id + "." + dannan::encoding::base64url(secret_bytes(fill)) + "\r\n";
}
const std::string root_key = bearer("root", 2);

UploadKey key_of(const std::string& tenant, const std::string& id, uint8_t fill, const std::string& scope) {
  return {id, upload_key_verifier(tenant, id, dannan::identity::Secret(std::span<const uint8_t>(secret_bytes(fill)))), scope};
}

// Each tenant with two keys: `ci` (filled with 1) writes under /builds, `root` (with 2) anywhere.
std::shared_ptr<const Tenants> keyed(std::vector<std::pair<std::string, uint64_t>> bounds, const std::function<void(Tenant&)>& change = {}) {
  auto out = std::make_shared<Tenants>(*tenants(std::move(bounds)));
  for (auto& [id, tenant] : out->records) {
    tenant.upload_keys = {key_of(id, "ci", 1, "/builds"), key_of(id, "root", 2, "/")};
    if (change) change(tenant);
  }
  return out;
}

UploadsOptions small() {
  UploadsOptions out;
  out.extent_bytes = 512 * 1024;
  return out;
}

struct Served {
  std::shared_ptr<const Tenants> given = keyed({{"acme", 10}});
  UploadsOptions options = small();
  size_t size = 1;
  uint64_t spool_principal = 2 << 20;
  uint64_t spool_overall = 4 << 20;
};

// Uploads and downloads of a cluster's namespace behind a real HTTP server, the spool on a simulated
// disk.
class Uploading : public HttpServing {
 public:
  explicit Uploading(Served setup = {}) : HttpServing(setup.given, setup.size) {
    const auto executor = cluster.world.io.get_executor();
    dannan::sched::WorkerPoolConfig config;
    config.threads = 3;
    config.schedule = [this](milliseconds after, std::function<void()> task) { cluster.world.after(static_cast<uint64_t>(after.count()), std::move(task)); };
    pool = std::make_unique<dannan::sched::WorkerPool>(config, gates, nullptr, &time, [] { return 0.0; });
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

    files = std::make_unique<Files>(
        cluster.stores.api(0), *cluster.names, [this] { return current; }, executor, dannan::status::ScopedLogger(log, "aonbharr.serve"), FilesOptions{});
    uploads = std::make_unique<Uploads>(
        cluster.stores.api(0), *cluster.names, *spool, [this] { return current; }, executor, cluster.time, wall,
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

  sim::Time time{cluster.world};
  sim::Disk disk{cluster.world.random};
  dannan::test::SteppedWall wall;
  dannan::sched::ClassGates gates{{}, {}, &time, [] { return 0.0; }};
  std::unique_ptr<dannan::sched::WorkerPool> pool;
  std::unique_ptr<Spool> spool;
  std::unique_ptr<Files> files;
  std::unique_ptr<Uploads> uploads;
};

json::object object_of(const Answer& answer) {
  const auto parsed = json::parse(answer.body());
  EXPECT_TRUE(parsed && parsed->is_object()) << answer.body();
  return parsed && parsed->is_object() ? parsed->as_object() : json::object{};
}
std::string text_at(const json::object& from, std::string_view name) {
  const auto* found = from.if_contains(name);
  EXPECT_TRUE(found && found->is_string()) << name;
  return found && found->is_string() ? std::string(found->as_string()) : std::string();
}
dannan::identity::Hash256 sha256_of(const std::string& text) { return dannan::identity::sha256({reinterpret_cast<const uint8_t*>(text.data()), text.size()}); }
std::string long_text(size_t size) {
  std::string out;
  for (size_t i = 0; out.size() < size; ++i) out += std::to_string(i) + ",";
  out.resize(size);
  return out;
}
#define ASSERT_SERVES(serving, tenant) ASSERT_TRUE((serving).cluster.serves(tenant)) << (serving).cluster.describe(tenant)

}  // namespace

TEST(ServeUploads, ANewPathIsA201WithItsEvidenceAndIsServed) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  const std::string body = "hello, world";
  const auto made = serving.upload("/a.html", body, root_key + "Content-Type: text/html; charset=utf-8\r\n");
  ASSERT_EQ(made.result_int(), 201u) << made.body();
  EXPECT_EQ(field(made, Field::content_type), "application/json");

  const auto found = serving.cluster.lookup("acme", "/a.html");
  ASSERT_EQ(found.outcome, LookupOutcome::found) << found.why;
  const auto sha = sha256_of(body);
  EXPECT_EQ(found.entry->content.sha256, sha.bytes);
  EXPECT_EQ(found.entry->content.length, body.size());
  EXPECT_EQ(found.entry->media_type, "text/html; charset=utf-8");
  EXPECT_EQ(found.entry->modified, static_cast<int64_t>(serving.wall.unix_ms() / 1000));
  EXPECT_EQ(found.entry->access, Access::everyone);
  EXPECT_TRUE(found.entry->cache.inherit);
  EXPECT_FALSE(found.entry->gzip);
  EXPECT_EQ(found.entry->principal, "key:root");

  const auto told = object_of(made);
  EXPECT_EQ(text_at(told, "path"), "/a.html");
  EXPECT_EQ(told.at("length").to_number<uint64_t>(), body.size());
  EXPECT_EQ(text_at(told, "sha256"), hex(sha));
  const auto& version = told.at("version").as_object();
  EXPECT_EQ(text_at(version, "stamp"), std::to_string(found.version.stamp)) << "a string, as a stamp is past a JSON reader's whole numbers";
  EXPECT_EQ(text_at(version, "node"), to_string(found.version.node));
  const auto& write = told.at("write").as_object();
  EXPECT_EQ(text_at(write, "durability"), "durable");
  ASSERT_EQ(write.at("copies").as_array().size(), 1u);
  const auto& copy = write.at("copies").as_array().at(0).as_object();
  EXPECT_EQ(text_at(copy, "node"), to_string(serving.cluster.nodes.id(0)));
  EXPECT_EQ(text_at(copy, "state"), "acknowledged");

  const auto got = serving.get("/a.html");
  EXPECT_EQ(got.result_int(), 200u);
  EXPECT_EQ(got.body(), body);
  EXPECT_EQ(field(got, Field::content_type), "text/html; charset=utf-8");
  EXPECT_EQ(field(got, Field::etag), field(made, Field::etag));
  EXPECT_FALSE(field(made, Field::etag).empty());
  EXPECT_TRUE(serving.spool_empties());
}

TEST(ServeUploads, AReplacedPathIsA200AndServesTheNewBytes) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  EXPECT_EQ(serving.upload("/a", "one").result_int(), 201u);
  EXPECT_EQ(serving.upload("/a", "two").result_int(), 200u);
  EXPECT_EQ(serving.get("/a").body(), "two");
}

// RFC 9110 8.3: without a Content-Type the recipient may assume application/octet-stream.
TEST(ServeUploads, AnEmptyBodyWithNoTypeIsAnEntry) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  const auto made = serving.upload("/empty", "");
  EXPECT_EQ(made.result_int(), 201u) << made.body();
  const auto got = serving.get("/empty");
  EXPECT_EQ(got.result_int(), 200u);
  EXPECT_EQ(got.body(), "");
  EXPECT_EQ(field(got, Field::content_type), "application/octet-stream");
}

TEST(ServeUploads, ABodyLongerThanAPieceArrivesWholeUpToTheExtent) {
  Served setup;
  setup.options.piece_bytes = 1000;
  setup.options.extent_bytes = 10'500;
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  dannan::listen::MemoryOptions narrow;
  narrow.capacity = 300;
  const auto body = long_text(10'500);
  const auto made = serving.exchange(serving.connect(narrow), Uploading::head("/long", body.size()) + body);
  ASSERT_TRUE(made);
  EXPECT_EQ(made->result_int(), 201u) << made->body();
  EXPECT_EQ(serving.get("/long").body(), body);
}

TEST(ServeUploads, TheConnectionCarriesTheNextRequestAfterAnUpload) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  const auto client = serving.connect();
  ASSERT_TRUE(serving.exchange(client, Uploading::head("/a", 3) + "one"));
  const auto next = serving.exchange(client, "GET /a HTTP/1.1\r\nHost: acme.org\r\n\r\n");
  ASSERT_TRUE(next);
  EXPECT_EQ(next->body(), "one");
}

// RFC 9110 10.1.1: 100 once the request is to be taken, or the final status in its place.
TEST(ServeUploads, AClientThatAsksFirstIsToldToGoOnOnlyWhenItsUploadIsTaken) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  const std::string expect = "Expect: 100-continue\r\n";
  const auto client = serving.connect();
  const auto go_on = serving.exchange(client, Uploading::head("/a", 3, root_key + expect));
  ASSERT_TRUE(go_on);
  EXPECT_EQ(go_on->result_int(), 100u);
  const auto made = serving.exchange(client, "one");
  ASSERT_TRUE(made);
  EXPECT_EQ(made->result_int(), 201u);
  EXPECT_EQ(serving.refused(Uploading::head("/a", 3, expect)).result_int(), 401u);
}

TEST(ServeUploads, WhatCanRefuseAnUploadRefusesItBeforeItsBody) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  const auto head = [](const std::string& fields, size_t length = 3, const std::string& path = "/a") { return Uploading::head(path, length, fields); };
  struct Case {
    std::string what;
    std::string text;
    unsigned status;
  };
  const std::vector<Case> cases = {
      {"no Host", "PUT /a HTTP/1.1\r\nContent-Length: 3\r\n" + root_key + "\r\n", 400},
      {"a Host not served", Uploading::head("/a", 3, root_key, "other.org"), 421},
      {"a path with no normal form", head(root_key, 3, "/a/../../b"), 400},
      {"no key", head(""), 401},
      {"a wrong key", head(bearer("root", 9)), 401},
      {"a key twice", head(root_key + root_key), 400},
      {"a key of another scope", head(bearer("ci", 1)), 403},
      {"If-Match", head(root_key + "If-Match: *\r\n"), 501},
      {"If-None-Match", head(root_key + "If-None-Match: *\r\n"), 501},
      {"If-Unmodified-Since", head(root_key + "If-Unmodified-Since: Sun, 06 Nov 1994 08:49:37 GMT\r\n"), 501},
      {"the key before a condition", head("If-Match: *\r\n"), 401},
      {"Content-Range", head(root_key + "Content-Range: bytes 0-2/10\r\n"), 400},
      {"Content-Encoding", head(root_key + "Content-Encoding: gzip\r\n"), 415},
      {"no length", "PUT /a HTTP/1.1\r\nHost: acme.org\r\n" + root_key + "\r\n", 411},
      {"a length not given ahead", "PUT /a HTTP/1.1\r\nHost: acme.org\r\nTransfer-Encoding: chunked\r\n" + root_key + "\r\n", 411},
      {"past one extent", head(root_key, 512 * 1024 + 1), 413},
      {"a digest field that is not one", head(root_key + "Content-Digest: sha-256=nonsense\r\n"), 400},
      {"a media type that is not one", head(root_key + "Content-Type: nonsense\r\n"), 400},
      {"two media types", head(root_key + "Content-Type: text/plain\r\nContent-Type: text/html\r\n"), 400},
  };
  for (const auto& one : cases) {
    SCOPED_TRACE(one.what);
    const auto got = serving.refused(one.text);
    EXPECT_EQ(got.result_int(), one.status) << got.body();
    EXPECT_EQ(got.count(Field::www_authenticate), one.status == 401 || one.what == "a key twice" || one.status == 403 ? 1u : 0u);
  }
  EXPECT_EQ(serving.spool->used(), 0u);
  EXPECT_EQ(serving.cluster.lookup("acme", "/a").outcome, LookupOutcome::absent);
}

TEST(ServeUploads, ALengthPastTheTenantsUploadMaxIsA413) {
  Served setup;
  setup.given = keyed({{"acme", 10}}, [](Tenant& tenant) { tenant.upload_max = 5; });
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  EXPECT_EQ(serving.refused(Uploading::head("/a", 6)).result_int(), 413u);
  EXPECT_EQ(serving.upload("/a", "12345").result_int(), 201u);
}

// RFC 9110 13.1.3: ignored for a method that is neither GET nor HEAD.
TEST(ServeUploads, IfModifiedSinceIsIgnored) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  EXPECT_EQ(serving.upload("/a", "one", root_key + "If-Modified-Since: Sun, 06 Nov 1994 08:49:37 GMT\r\n").result_int(), 201u);
}

TEST(ServeUploads, ATenantNotYetWritableIsToldToTryAgain) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  serving.current = keyed({{"acme", 10}, {"late", 10}});  // in force, and its space not followed yet
  const auto late = serving.refused(Uploading::head("/a", 3, root_key, "late.org"));
  EXPECT_EQ(late.result_int(), 503u);
  EXPECT_EQ(late.count(Field::retry_after), 1u);
  serving.current = nullptr;
  EXPECT_EQ(serving.refused(Uploading::head("/a", 3)).result_int(), 503u);
  serving.current = keyed({{"acme", 10}});
}

TEST(ServeUploads, ANewPathPastTheEntryBoundIsA507AndAReplaceIsNot) {
  Served setup;
  setup.given = keyed({{"acme", 1}});
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  ASSERT_EQ(serving.upload("/a", "one").result_int(), 201u);
  ASSERT_TRUE(serving.cluster.counts("acme", 1)) << serving.cluster.describe("acme");
  EXPECT_EQ(serving.refused(Uploading::head("/b", 3)).result_int(), 507u) << "before its body";
  EXPECT_EQ(serving.upload("/a", "two").result_int(), 200u);
}

TEST(ServeUploads, TheSpoolsBoundsRefuseBeforeTheBody) {
  Served setup;
  setup.given = keyed({{"acme", 10}, {"brea", 10}});
  setup.spool_principal = 20'000;
  setup.spool_overall = 30'000;
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  ASSERT_SERVES(serving, "brea");
  EXPECT_EQ(serving.refused(Uploading::head("/a", 20'001)).result_int(), 413u) << "it would never be admitted";

  // An upload under way holds its whole length from its head.
  const auto slow = serving.connect();
  const auto go_on = serving.exchange(slow, Uploading::head("/slow", 15'000, root_key + "Expect: 100-continue\r\n"));
  ASSERT_TRUE(go_on);
  ASSERT_EQ(go_on->result_int(), 100u);
  EXPECT_EQ(serving.spool->used(), 15'000u);
  const auto own = serving.refused(Uploading::head("/a", 6000));
  EXPECT_EQ(own.result_int(), 429u);
  EXPECT_EQ(own.count(Field::retry_after), 1u);
  const auto overall = serving.refused(Uploading::head("/a", 16'000, root_key, "brea.org"));
  EXPECT_EQ(overall.result_int(), 503u);
  EXPECT_EQ(overall.count(Field::retry_after), 1u);
  EXPECT_EQ(serving.upload("/a", long_text(6000), root_key, "brea.org").result_int(), 201u) << "another tenant's key of the same name has its own share";

  const auto made = serving.exchange(slow, long_text(15'000));
  ASSERT_TRUE(made);
  EXPECT_EQ(made->result_int(), 201u);
  EXPECT_TRUE(serving.spool_empties());
}

TEST(ServeUploads, ABodyIsHeldAgainstTheDigestSentWithIt) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  const auto digest = [](const std::string& of) { return root_key + "Content-Digest: sha-256=:" + dannan::encoding::base64(sha256_of(of).bytes) + ":\r\n"; };
  EXPECT_EQ(serving.upload("/a", "hello", digest("other")).result_int(), 400u);
  EXPECT_EQ(serving.cluster.lookup("acme", "/a").outcome, LookupOutcome::absent);
  EXPECT_FALSE(serving.cluster.stores.api(0).objects().locally_available(sha256_of("hello"))) << "nothing is written for a body that is wrong";
  EXPECT_EQ(serving.upload("/a", "hello", digest("hello")).result_int(), 201u);
}

TEST(ServeUploads, AClientThatGoesAwayLeavesNothing) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  {
    const auto client = serving.connect();
    const auto go_on = serving.exchange(client, Uploading::head("/a", 10'000, root_key + "Expect: 100-continue\r\n"));
    ASSERT_TRUE(go_on);
    ASSERT_EQ(go_on->result_int(), 100u);
    const auto reading = serving.begin(client, long_text(5000));
    serving.cluster.run_for(milliseconds(50));
    boost::system::error_code ignored;
    client->carrier->close(ignored);
    EXPECT_TRUE(serving.cluster.until([&] { return reading.ended->has_value(); }));
  }
  EXPECT_TRUE(serving.spool_empties());
  EXPECT_EQ(serving.cluster.lookup("acme", "/a").outcome, LookupOutcome::absent);
}

// The one rule: nothing is acknowledged before it is as durable as it was asked to be.
TEST(ServeUploads, AWriteShortOfItsCopiesIsA503AndNamesNothing) {
  Served setup;
  setup.size = 3;
  setup.options.write_deadline = milliseconds(1000);
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  serving.cluster.nodes.network().partition({{0}, {1, 2}});
  const auto got = serving.upload("/a", "hello");
  EXPECT_EQ(got.result_int(), 503u) << got.body();
  EXPECT_EQ(got.count(Field::retry_after), 1u);
  serving.cluster.nodes.network().heal();
  EXPECT_EQ(serving.cluster.lookup("acme", "/a").outcome, LookupOutcome::absent);
}

// Law 4: the second waits on disk for the first's place in memory, and begins nothing once late.
TEST(ServeUploads, AnUploadThatWaitedPastItsDeadlineWritesNothing) {
  Served setup;
  setup.size = 3;
  setup.options.writing_max = 1;
  setup.options.write_deadline = milliseconds(1500);
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  serving.cluster.nodes.network().partition({{0}, {1, 2}});
  const auto first = serving.begin(serving.connect(), Uploading::head("/a", 5) + "first");
  serving.cluster.run_for(milliseconds(200));
  const auto second = serving.begin(serving.connect(), Uploading::head("/b", 6) + "second");
  serving.cluster.run_for(milliseconds(200));
  EXPECT_FALSE(second.ended->has_value());
  serving.cluster.time.advance(milliseconds(1500));
  const auto late = serving.finish(second);
  ASSERT_TRUE(late);
  EXPECT_EQ(late->result_int(), 503u);
  const auto short_of = serving.finish(first);
  ASSERT_TRUE(short_of);
  EXPECT_EQ(short_of->result_int(), 503u);
  EXPECT_FALSE(serving.cluster.stores.api(0).objects().locally_available(sha256_of("second")));
  EXPECT_TRUE(serving.spool_empties());
}

TEST(ServeUploads, UploadsAtOnceAreAllAnsweredThroughOnePlace) {
  Served setup;
  setup.options.writing_max = 1;
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  std::vector<HttpServing::Reading> all;
  for (int i = 0; i < 6; ++i) all.push_back(serving.begin(serving.connect(), Uploading::head("/" + std::to_string(i), 1) + std::to_string(i)));
  for (int i = 0; i < 6; ++i) {
    const auto made = serving.finish(all[i]);
    ASSERT_TRUE(made) << i;
    EXPECT_EQ(made->result_int(), 201u) << made->body();
    EXPECT_EQ(serving.get("/" + std::to_string(i)).body(), std::to_string(i));
  }
}

TEST(ServeUploads, AStopAnswersTheUploadsInFlightAndTakesNoMore) {
  Served setup;
  setup.size = 3;
  setup.options.writing_max = 1;
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  serving.cluster.nodes.network().partition({{0}, {1, 2}});
  const auto writing = serving.begin(serving.connect(), Uploading::head("/a", 5) + "first");
  const auto waiting = serving.begin(serving.connect(), Uploading::head("/b", 6) + "second");
  serving.cluster.run_for(milliseconds(200));
  EXPECT_FALSE(writing.ended->has_value());
  serving.uploads->stop();
  EXPECT_TRUE(serving.cluster.until([&] { return writing.ended->has_value() && waiting.ended->has_value(); }, std::chrono::seconds(5)))
      << "the write is cancelled, not waited out";
  for (const auto& reading : {writing, waiting}) {
    const auto got = serving.finish(reading);
    ASSERT_TRUE(got);
    EXPECT_EQ(got->result_int(), 503u);
  }
  EXPECT_EQ(serving.refused(Uploading::head("/c", 3)).result_int(), 503u);
  EXPECT_EQ(serving.remove("/c").result_int(), 503u);
}

TEST(ServeUploads, ADeleteIsA200WithItsEvidenceEachTime) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  ASSERT_EQ(serving.upload("/a", "one").result_int(), 201u);
  const auto gone = serving.remove("/a");
  ASSERT_EQ(gone.result_int(), 200u) << gone.body();
  const auto told = object_of(gone);
  EXPECT_EQ(text_at(told, "path"), "/a");
  EXPECT_NE(text_at(told.at("version").as_object(), "stamp"), "0");
  EXPECT_EQ(serving.get("/a").result_int(), 404u);
  EXPECT_EQ(serving.remove("/a").result_int(), 200u) << "a client repeating one whose answer it lost";
}

TEST(ServeUploads, ADeleteIsRefusedAsAPutIs) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  ASSERT_EQ(serving.upload("/a", "one").result_int(), 201u);
  EXPECT_EQ(serving.remove("/a", "").result_int(), 401u);
  EXPECT_EQ(serving.remove("/a", bearer("ci", 1)).result_int(), 403u);
  EXPECT_EQ(serving.remove("/a", root_key + "If-Match: *\r\n").result_int(), 501u);
  EXPECT_EQ(serving.get("/a").body(), "one");
}

TEST(ServeUploads, OptionsOutOfBoundsAreRefused) {
  Uploading serving;
  const auto make = [&](const std::function<void(UploadsOptions&)>& change) {
    auto options = small();
    change(options);
    Uploads(
        serving.cluster.stores.api(0), *serving.cluster.names, *serving.spool, [] { return nullptr; }, serving.cluster.world.io.get_executor(),
        serving.cluster.time, serving.wall, dannan::status::ScopedLogger(serving.log, "aonbharr.uploads"), options);
  };
  EXPECT_THROW(make([](UploadsOptions& o) { o.extent_bytes = 0; }), std::invalid_argument);
  EXPECT_THROW(make([](UploadsOptions& o) { o.piece_bytes = 0; }), std::invalid_argument);
  EXPECT_THROW(make([](UploadsOptions& o) { o.writing_max = 0; }), std::invalid_argument);
  EXPECT_THROW(make([](UploadsOptions& o) { o.tries_max = 0; }), std::invalid_argument);
  EXPECT_THROW(make([](UploadsOptions& o) { o.write_deadline = milliseconds(0); }), std::invalid_argument);
  EXPECT_THROW(make([](UploadsOptions& o) { o.idle = o.write_deadline; }), std::invalid_argument);
}
