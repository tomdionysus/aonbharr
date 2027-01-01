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
// 15.5.12, 15.5.14 and 15.5.16 (411, 413, 415). RFC 9112 6.1, 6.3 and 7.1 (a body sent in chunks). RFC 9530 2 (Content-Digest). RFC 6750 3 (the
// challenge). RFC 6585 4 (429).

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/serve/upload_key.h"
#include "aonbharr/serve/uploads.h"
#include "aonbharr/test/fixtures/keys.h"
#include "aonbharr/test/fixtures/uploading.h"
#include "dagda/heads/spaces.h"
#include "dannan/identity/crypto.h"
#include "dannan/json/json.h"

namespace {

using namespace aonbharr::names;
using namespace aonbharr::names::test;
using namespace aonbharr::serve::test;
using namespace aonbharr::serve;
using std::chrono::milliseconds;

dannan::identity::Hash256 sha256_of(const std::string& text) { return dannan::identity::sha256({reinterpret_cast<const uint8_t*>(text.data()), text.size()}); }
std::string long_text(size_t size) {
  std::string out;
  for (size_t i = 0; out.size() < size; ++i) out += std::to_string(i) + ",";
  out.resize(size);
  return out;
}

// Holds the thread that does every head space's work on node 0 from the moment the next put's
// commit is about to be handed to it, so that commit is answered late and never begun. Let go at the
// latest when this ends, as the store cannot stop before.
class SpacesHeld {
 public:
  explicit SpacesHeld(Uploading& serving) : _serving(serving) {
    _serving.cluster.clock.tell([this](std::size_t reading) {
      if (reading != commit_reading) return;
      _held = _serving.cluster.stores.node(0).spaces()->submit([until = _until] { until.wait(); });
    });
  }
  ~SpacesHeld() {
    _serving.cluster.clock.tell({});
    let_go();
  }
  SpacesHeld(const SpacesHeld&) = delete;
  SpacesHeld& operator=(const SpacesHeld&) = delete;

  bool held() const { return _held; }
  void let_go() {
    if (!std::exchange(_gone, true)) _end.set_value();
  }

 private:
  Uploading& _serving;
  std::promise<void> _end;
  const std::shared_future<void> _until = _end.get_future().share();
  bool _held = false;
  bool _gone = false;
};

// An upload of "hello" to /a whose first commit does not finish, `between` written to the path
// before its second try reads it. The answer to it, none if it went otherwise.
std::optional<Answer> tried_again(Uploading& serving, const std::function<std::vector<RegisterOp>()>& between) {
  const auto space = serving.cluster.space_of("acme");
  PathsCluster::Queued queued;
  std::optional<Answer> out;
  {
    SpacesHeld spaces(serving);
    const auto reading = serving.begin(serving.connect(), Uploading::head("/a", 5) + "hello");
    EXPECT_TRUE(serving.cluster.until([&] { return serving.log->count(dannan::status::LogLevel::warn, "/a: try 1 of its commit did not finish") == 1; }));
    EXPECT_TRUE(spaces.held());
    queued = serving.cluster.queue(space, between());
    spaces.let_go();
    out = serving.finish(reading);
  }
  EXPECT_TRUE(serving.cluster.was_made(queued));
  return out;
}
Served with_short_commits() {
  Served out;
  out.options.tries_max = 2;
  out.paths.deadline = milliseconds(2000);
  return out;
}

// The stack's web standard, "Changes": a write short of its spread says so in a header and in the body.
void says_short(const Answer& answer, uint64_t held, uint64_t sought) {
  EXPECT_EQ(answer["Tir-Spread"], "held=" + std::to_string(held) + ", sought=" + std::to_string(sought));
  const auto told = object_of(answer);
  ASSERT_TRUE(told.contains("spread")) << answer.body();
  const auto& spread = told.at("spread").as_object();
  EXPECT_EQ(spread.at("held").to_number<uint64_t>(), held);
  EXPECT_EQ(spread.at("sought").to_number<uint64_t>(), sought);
}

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
  EXPECT_EQ(text_at(write, "durability"), "replicated") << "what a tenant asks for unless it says otherwise";
  EXPECT_FALSE(told.contains("spread")) << "every member that may hold it does, so a cluster of one is not short";
  EXPECT_EQ(made.count("Tir-Spread"), 0u);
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

// "A single-page app", "Cache-Control on an upload": the file's own from then on, and the tenant's
// again once it is put without one.
TEST(ServeUploads, TheCacheControlSentIsTheOneServed) {
  Served setup;
  setup.given = keyed({{"acme", 10}}, [](Tenant& tenant) { tenant.cache.max_age = 60; });
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  ASSERT_EQ(serving.upload("/a", "one", root_key + "Cache-Control: max-age=31536000\r\nCache-Control: Immutable\r\n").result_int(), 201u);
  EXPECT_EQ(field(serving.get("/a"), Field::cache_control), "immutable, max-age=31536000");
  ASSERT_EQ(serving.upload("/a", "two").result_int(), 200u);
  EXPECT_EQ(field(serving.get("/a"), Field::cache_control), "max-age=60");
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
      {"a length both ways", "PUT /a HTTP/1.1\r\nHost: acme.org\r\nContent-Length: 3\r\nTransfer-Encoding: chunked\r\n" + root_key + "\r\n", 400},
      {"past one extent", head(root_key, 512 * 1024 + 1), 413},
      {"a digest field that is not one", head(root_key + "Content-Digest: sha-256=nonsense\r\n"), 400},
      {"a media type that is not one", head(root_key + "Content-Type: nonsense\r\n"), 400},
      {"a directive that is not kept", head(root_key + "Cache-Control: public, max-age=60\r\n"), 400},
      {"two media types", head(root_key + "Content-Type: text/plain\r\nContent-Type: text/html\r\n"), 400},
      // RFC 9110 15.5.15 and nginx's large_client_header_buffers, 8 KiB by default.
      {"a target past one line", head(root_key, 3, "/" + std::string(8192, 'a')), 414},
      {"a media type past one line", head(root_key + "Content-Type: text/plain; a=" + std::string(8192, 'b') + "\r\n"), 400},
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

// RFC 9112 7.1: nginx takes a body sent in chunks, its length known only at its end, and so does
// Aonbharr, up to the most an upload may be.
TEST(ServeUploads, ABodySentInChunksIsAnEntryOfTheLengthThatCame) {
  Uploading serving;
  ASSERT_SERVES(serving, "acme");
  const std::string chunked = "PUT /c HTTP/1.1\r\nHost: acme.org\r\nTransfer-Encoding: chunked\r\n" + root_key + "\r\n";
  const auto client = serving.connect();
  const auto made = serving.exchange(client, chunked + "3\r\none\r\n4\r\n two\r\n0\r\n\r\n");
  ASSERT_TRUE(made);
  EXPECT_EQ(made->result_int(), 201u) << made->body();
  const auto got = serving.get("/c");
  EXPECT_EQ(got.body(), "one two");
  EXPECT_EQ(field(got, Field::content_length), "7");
  EXPECT_TRUE(serving.spool_empties());

  // Past the most an upload may be, it is refused once that much has come, and nothing is kept.
  const auto body = long_text(512 * 1024 + 1);
  char size[32];
  std::snprintf(size, sizeof size, "%zx", body.size());
  const auto past = serving.exchange(serving.connect(), chunked + size + "\r\n" + body + "\r\n0\r\n\r\n");
  ASSERT_TRUE(past);
  EXPECT_EQ(past->result_int(), 413u) << past->body();
  EXPECT_EQ(serving.get("/c").body(), "one two");
  EXPECT_TRUE(serving.spool_empties());
}

// "A single-page app", "The headers": an upload's answers are the tenant's as much as a file's are.
TEST(ServeUploads, TheTenantsHeadersAreOnEveryAnswerOfItsOwn) {
  Served setup;
  setup.given = keyed({{"acme", 1}}, [](Tenant& tenant) { tenant.headers = {{"x-content-type-options", "nosniff"}}; });
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  const auto carries = [](const Answer& got, unsigned status) {
    EXPECT_EQ(got.result_int(), status) << got.body();
    EXPECT_EQ(std::string(got["X-Content-Type-Options"]), "nosniff") << status;
  };
  carries(serving.upload("/a", "one"), 201);
  ASSERT_TRUE(serving.cluster.counts("acme", 1)) << serving.cluster.describe("acme");
  carries(serving.refused(Uploading::head("/b", 3)), 507);
  carries(serving.refused(Uploading::head("/a", 3, "")), 401);
  carries(serving.refused(Uploading::head("/a", 3, bearer("ci", 1))), 403);
  carries(serving.refused(Uploading::head("/a", 3, root_key + "If-Match: *\r\n")), 501);
  carries(serving.refused(Uploading::head("/a", 512 * 1024 + 1)), 413);
  carries(serving.remove("/a"), 200);
  serving.uploads->stop();
  EXPECT_EQ(serving.refused(Uploading::head("/a", 3)).count("X-Content-Type-Options"), 0u) << "stopped: no tenant is looked for";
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

// A lookup that ends at the fallback has not found the path asked for.
TEST(ServeUploads, TheFallbackMakesNoRoomInAFullTenant) {
  Served setup;
  setup.given = keyed({{"acme", 1}}, [](Tenant& tenant) { tenant.fallback = "/app.html"; });
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  ASSERT_EQ(serving.upload("/app.html", "one").result_int(), 201u);
  ASSERT_TRUE(serving.cluster.counts("acme", 1)) << serving.cluster.describe("acme");
  EXPECT_EQ(serving.refused(Uploading::head("/b", 3)).result_int(), 507u);
  EXPECT_EQ(serving.upload("/app.html", "two").result_int(), 200u);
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

// The one rule: nothing is acknowledged before it is as durable as it was asked to be. The client is told that
// it is not confirmed, and how many copies there are: the write is kept where it was made, and refuses nothing.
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
  EXPECT_EQ(got.body(), "not confirmed: members that hold the file: 1; its set: 3; asked for: `replicated`; send it again\n");
  serving.cluster.nodes.network().heal();
  EXPECT_EQ(serving.cluster.lookup("acme", "/a").outcome, LookupOutcome::absent);
}

// P3.3: what is acknowledged outlives any one node that holds it, so one copy is never enough where the
// content's set has more members, however long ago they went away. The tenant asks for the default. The
// 503 leaves nothing a later read takes for the file, so the same upload made again is a new path's.
TEST(ServeUploads, AnUploadToAMemberLongAloneIsA503AndMadeAgainAfterTheHealIsA201) {
  Served setup;
  setup.size = 3;
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  serving.cluster.nodes.network().partition({{0}, {1, 2}});
  ASSERT_TRUE(serving.cluster.comes_to_see_no_peer(0));
  const auto got = serving.upload("/a", "hello");
  EXPECT_EQ(got.result_int(), 503u) << got.body();
  EXPECT_EQ(got.count(Field::retry_after), 1u);
  EXPECT_EQ(serving.log->count(dannan::status::LogLevel::warn, "/a: the object is short of the copies"), 1u) << "refused for another reason";
  EXPECT_EQ(got.body(), "not confirmed: members that hold the file: 1; its set: 3; asked for: `replicated`; send it again\n");
  EXPECT_EQ(serving.cluster.lookup("acme", "/a").outcome, LookupOutcome::absent);
  EXPECT_TRUE(serving.spool_empties());

  serving.cluster.nodes.network().heal();
  ASSERT_TRUE(serving.cluster.until([&] { return everyone_knows_everyone(serving.cluster.nodes); }, std::chrono::seconds(120)));
  ASSERT_SERVES(serving, "acme");
  EXPECT_EQ(serving.cluster.lookup("acme", "/a").outcome, LookupOutcome::absent);
  const auto again = serving.upload("/a", "hello");
  EXPECT_EQ(again.result_int(), 201u) << again.body();
  EXPECT_EQ(serving.get("/a").body(), "hello");
  EXPECT_TRUE(serving.spool_empties());
}

// The cluster design, 3.1 (R9): a tenant that takes one copy as enough is never refused for want of others, and
// the answer says that there is one. The others have the file once they are back.
// Disabled, not weakened, until Dagda acknowledges a path's commit on `held` (its G2): below that, a member alone
// cannot learn that its commit stands, and the case is red for that cause alone.
TEST(ServeUploads, DISABLED_ATenantOfTheOneNodeLevelIsAnsweredByAMemberAlone) {
  Served setup;
  setup.size = 3;
  setup.given = keyed({{"acme", 10}}, [](Tenant& tenant) { tenant.durability = Durability::persisted; });
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  serving.cluster.nodes.network().partition({{0}, {1, 2}});
  ASSERT_TRUE(serving.cluster.comes_to_see_no_peer(0));
  const auto made = serving.upload("/a", "hello");
  ASSERT_EQ(made.result_int(), 201u) << made.body();
  const auto told = object_of(made);
  const auto& write = told.at("write").as_object();
  EXPECT_EQ(text_at(write, "durability"), "persisted");
  says_short(made, 1, 3);
  EXPECT_EQ(serving.log->count(dannan::status::LogLevel::warn, "/a: stored, and not every member that is to hold it is known to"), 1u);
  EXPECT_EQ(serving.get("/a").body(), "hello");

  serving.cluster.nodes.network().heal();
  const auto everywhere = [&] {
    for (std::size_t i = 0; i < 3; ++i)
      if (!serving.cluster.stores.api(i).objects().locally_available(sha256_of("hello"))) return false;
    return true;
  };
  EXPECT_TRUE(serving.cluster.until(everywhere, std::chrono::seconds(120)));
}

// P3.3 from the other side: one member of three long away leaves the two copies the promise needs.
TEST(ServeUploads, AnUploadWithOneMemberOfThreeLongAwayIsA201OnTwoCopies) {
  Served setup;
  setup.size = 3;
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  serving.cluster.nodes.network().partition({{0, 1}, {2}});
  ASSERT_TRUE(serving.cluster.comes_to_see_no_peer(2));
  const auto counts_the_third = [&] {
    const auto active = serving.cluster.nodes.node(0).context().nodes().active();
    return std::any_of(active.begin(), active.end(), [&](const auto& record) { return record.id == serving.cluster.nodes.id(2); });
  };
  ASSERT_TRUE(serving.cluster.until([&] { return !counts_the_third(); }, std::chrono::seconds(90)));
  const auto made = serving.upload("/a", "hello");
  ASSERT_EQ(made.result_int(), 201u) << made.body();
  const auto told = object_of(made);
  size_t held = 0;
  for (const auto& copy : told.at("write").as_object().at("copies").as_array())
    if (text_at(copy.as_object(), "state") == "acknowledged") ++held;
  EXPECT_EQ(held, 2u) << made.body();
}

// P3.3 at the default level: a majority of the set is enough while a member that has just stopped is still
// counted as live, and the answer says how many members hold the file of how many sought. `durable` is the tenant's to choose, and
// waits for that member, so it answers 503 meanwhile.
TEST(ServeUploads, WithOneOfFourStillCountedAsLiveTheDefaultIsA201AndDurableIsA503) {
  for (const bool durable : {false, true}) {
    SCOPED_TRACE(durable ? "durable" : "the default");
    Served setup;
    setup.size = 4;
    setup.replicas = 4;
    setup.dead_after = long_counted;
    setup.options.write_deadline = milliseconds(10000);  // answered well before the member is counted gone
    if (durable) setup.given = keyed({{"acme", 10}}, [](Tenant& tenant) { tenant.durability = Durability::durable; });
    Uploading serving(setup);
    ASSERT_SERVES(serving, "acme");
    const auto counted = [&] { return serving.cluster.nodes.node(0).context().nodes().active().size(); };
    const auto all = counted();
    serving.cluster.nodes.network().partition({{0, 1, 2}, {3}});
    const auto got = serving.upload("/one-away", "hello, three");
    EXPECT_EQ(counted(), all) << "the member is no longer counted, so this proves nothing";
    if (durable) {
      EXPECT_EQ(got.result_int(), 503u) << got.body();
      continue;
    }
    ASSERT_EQ(got.result_int(), 201u) << got.body();
    const auto told = object_of(got);
    const auto& write = told.at("write").as_object();
    EXPECT_EQ(text_at(write, "durability"), "replicated");
    says_short(got, 3, 4);
    EXPECT_EQ(serving.get("/one-away").body(), "hello, three");
  }
}

// P3.3 at four copies of four members, `durable` asked for: a majority is three, so one member that is no longer
// counted may be away and two may not.
TEST(ServeUploads, AtFourCopiesAnUploadNeedsThreeMembers) {
  Served setup;
  setup.size = 4;
  setup.replicas = 4;
  setup.given = keyed({{"acme", 10}}, [](Tenant& tenant) { tenant.durability = Durability::durable; });
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  const auto acknowledged = [](const Answer& answer) {
    const auto told = object_of(answer);
    size_t held = 0;
    for (const auto& copy : told.at("write").as_object().at("copies").as_array())
      if (text_at(copy.as_object(), "state") == "acknowledged") ++held;
    return held;
  };
  const auto counted = [&] { return serving.cluster.nodes.node(0).context().nodes().active().size(); };
  const auto whole = serving.upload("/whole", "hello");
  ASSERT_EQ(whole.result_int(), 201u) << whole.body();
  EXPECT_EQ(acknowledged(whole), 4u) << whole.body();

  const auto all = counted();
  serving.cluster.nodes.network().partition({{0, 1, 2}, {3}});
  ASSERT_TRUE(serving.cluster.until([&] { return counted() == all - 1; }, std::chrono::seconds(90)));
  const auto made = serving.upload("/one-away", "hello, three");
  ASSERT_EQ(made.result_int(), 201u) << made.body();
  EXPECT_EQ(acknowledged(made), 3u) << made.body();

  serving.cluster.nodes.network().partition({{0, 1}, {2, 3}});
  ASSERT_TRUE(serving.cluster.until([&] { return counted() == all - 2; }, std::chrono::seconds(90)));
  const auto refused = serving.upload("/two-away", "hello, two");
  EXPECT_EQ(refused.result_int(), 503u) << refused.body();
  EXPECT_EQ(serving.log->count(dannan::status::LogLevel::warn, "/two-away: the object is short of the copies"), 1u) << "refused for another reason";
  EXPECT_EQ(refused.body(), "not confirmed: members that hold the file: 2; its set: 4; asked for: `durable`; send it again\n");
  EXPECT_EQ(serving.get("/one-away").body(), "hello, three") << "what is held is still served";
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

// "Writes": a commit that did not finish may have landed all the same. The second try finds its own
// record by the upload's id, and undoes neither another's write nor a DELETE.
TEST(ServeUploads, AnUploadWhoseFirstCommitLandedUnseenIsWrittenOnce) {
  Uploading serving(with_short_commits());
  ASSERT_SERVES(serving, "acme");
  auto own = serving.cluster.entry("hello");
  const auto made = tried_again(serving, [&] {
    own.upload = serving.drawn;
    return std::vector<RegisterOp>{put_op("/a", own)};
  });
  ASSERT_TRUE(made);
  EXPECT_EQ(made->result_int(), 201u) << made->body();
  const auto found = serving.cluster.lookup("acme", "/a");
  EXPECT_EQ(found.entry, std::optional<Entry>(own)) << "written a second time";
  EXPECT_EQ(text_at(object_of(*made).at("version").as_object(), "stamp"), std::to_string(found.version.stamp));
}

TEST(ServeUploads, AnUploadTriedAgainDoesNotUndoAnothersOfEqualContent) {
  Uploading serving(with_short_commits());
  ASSERT_SERVES(serving, "acme");
  const auto others = serving.cluster.entry("hello");
  const auto made = tried_again(serving, [&] { return std::vector<RegisterOp>{put_op("/a", others)}; });
  ASSERT_TRUE(made);
  EXPECT_EQ(made->result_int(), 503u) << made->body();
  EXPECT_EQ(serving.cluster.lookup("acme", "/a").entry, std::optional<Entry>(others));
}

TEST(ServeUploads, AnUploadTriedAgainDoesNotUndoADelete) {
  Uploading serving(with_short_commits());
  ASSERT_SERVES(serving, "acme");
  const auto made = tried_again(serving, [] { return std::vector<RegisterOp>{RegisterOp::remove("/a")}; });
  ASSERT_TRUE(made);
  EXPECT_EQ(made->result_int(), 503u) << made->body();
  EXPECT_EQ(serving.cluster.lookup("acme", "/a").outcome, LookupOutcome::absent);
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
        serving.cluster.time, serving.wall, [] { return UploadId{}; }, dannan::status::ScopedLogger(serving.log, "aonbharr.uploads"), options);
  };
  EXPECT_THROW(make([](UploadsOptions& o) { o.extent_bytes = 0; }), std::invalid_argument);
  EXPECT_THROW(make([](UploadsOptions& o) { o.piece_bytes = 0; }), std::invalid_argument);
  EXPECT_THROW(make([](UploadsOptions& o) { o.writing_max = 0; }), std::invalid_argument);
  EXPECT_THROW(make([](UploadsOptions& o) { o.tries_max = 0; }), std::invalid_argument);
  EXPECT_THROW(make([](UploadsOptions& o) { o.write_deadline = milliseconds(0); }), std::invalid_argument);
  EXPECT_THROW(make([](UploadsOptions& o) { o.idle = o.write_deadline; }), std::invalid_argument);
  EXPECT_THROW(make([](UploadsOptions& o) { o.line_bytes = 0; }), std::invalid_argument);
}

// The operator's line binds what an upload stores or keys: its target, its media type, its
// Cache-Control and its digests; up to it each is taken.
TEST(ServeUploads, TheHeaderLineIsTheOperators) {
  Served setup;
  setup.options.line_bytes = 100;
  Uploading serving(setup);
  ASSERT_SERVES(serving, "acme");
  EXPECT_EQ(serving.upload("/" + std::string(100, 'a'), "one").result_int(), 414u);
  EXPECT_EQ(serving.upload("/" + std::string(99, 'a'), "one").result_int(), 201u);
  const std::string type = "text/plain; a=" + std::string(100 - 14, 'b');
  ASSERT_EQ(type.size(), 100u);
  EXPECT_EQ(serving.upload("/b", "one", root_key + "Content-Type: " + type + "b\r\n").result_int(), 400u);
  EXPECT_EQ(serving.upload("/b", "one", root_key + "Content-Type: " + type + "\r\n").result_int(), 201u);
  EXPECT_EQ(serving.upload("/c", "one", root_key + "Cache-Control: max-age=1" + std::string(100, ',') + "\r\n").result_int(), 400u);
  EXPECT_TRUE(serving.spool_empties());
}
