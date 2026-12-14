//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The listing of a tenant's paths and the document that describes it, over an HTTP connection held in
// memory, against the note TODO/2026-12-07-namespace-and-entries.md ("Operating", "Listing") and the
// specification's 5.4: only under a key of the tenant's, never past its scope, a page at a time.
// RFC 6750 3 (the challenge); RFC 9110 9.1 (HEAD wherever GET is); OpenAPI 3.1 4.8.

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/path.h"
#include "aonbharr/serve/listing_query.h"
#include "aonbharr/serve/paths_api.h"
#include "aonbharr/test/fixtures/keys.h"
#include "aonbharr/test/fixtures/serving.h"
#include "aonbharr/version.h"

namespace {

using namespace aonbharr::names;
using namespace aonbharr::names::test;
using namespace aonbharr::serve;
using namespace aonbharr::serve::test;

const std::string ci_key = bearer("ci", 1);  // covers /builds, as the fixture has it
const std::string acme = "/api/v1/tenants/acme/paths";

class Operating : public HttpServing {
 public:
  explicit Operating(std::shared_ptr<const Tenants> given = keyed({{"acme", 100}, {"other", 100}}), NamespaceOptions options = {})
      : HttpServing(std::move(given), 1, options) {
    api = std::make_unique<PathsApi>(
        *cluster.names, [this] { return current; }, cluster.world.io.get_executor(), dannan::status::ScopedLogger(log, "aonbharr.api"));
    dannan::http::Router router;
    api->add_routes(router);
    start(std::move(router));
  }
  ~Operating() {
    shut();
    api->stop();
  }

  Answer list(const std::string& target, const std::string& fields = root_key, const std::string& method = "GET") {
    const auto got = exchange(connect(), method + " " + target + " HTTP/1.1\r\nHost: node.example\r\n" + fields + "\r\n");
    EXPECT_TRUE(got) << target;
    return got.value_or(Answer{});
  }
  void put(const std::vector<std::string>& paths, const std::string& tenant = "acme") {
    const auto entry = cluster.entry("hello");
    for (const auto& path : paths) ASSERT_EQ(cluster.put(tenant, path, entry).outcome, WriteOutcome::committed) << path;
  }

  std::unique_ptr<PathsApi> api;
};

std::vector<std::string> paths_of(const Answer& answer) {
  std::vector<std::string> out;
  const auto got = object_of(answer);
  const auto* paths = got.if_contains("paths");
  EXPECT_TRUE(paths && paths->is_array()) << answer.body();
  if (paths && paths->is_array())
    for (const auto& item : paths->as_array()) out.push_back(text_at(item.as_object(), "path"));
  return out;
}

#define ASSERT_SERVES(serving, tenant) ASSERT_TRUE((serving).cluster.serves(tenant)) << (serving).cluster.describe(tenant)

}  // namespace

TEST(ServePathsApi, ListsATenantsPathsWithWhatEachServes) {
  Operating serving;
  ASSERT_SERVES(serving, "acme");
  ASSERT_SERVES(serving, "other");
  serving.put({"/b", "/a.txt"});
  serving.put({"/secret"}, "other");
  const auto got = serving.list(acme);
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  EXPECT_EQ(field(got, Field::content_type), "application/json");
  EXPECT_EQ(field(got, Field::cache_control), "no-store");
  EXPECT_EQ(paths_of(got), (std::vector<std::string>{"/a.txt", "/b"}));

  const auto whole = object_of(got);
  EXPECT_FALSE(whole.contains("next"));
  EXPECT_EQ(text_at(whole, "tenant"), "acme");
  EXPECT_EQ(text_at(whole, "under"), "/");
  const auto& first = whole.at("paths").as_array().at(0).as_object();
  const auto found = serving.cluster.lookup("acme", "/a.txt");
  ASSERT_TRUE(found.entry);
  EXPECT_EQ(first.at("length").to_number<uint64_t>(), 5u);
  EXPECT_EQ(text_at(first, "sha256"), dannan::encoding::hex(found.entry->content.sha256));
  EXPECT_EQ(text_at(first, "media_type"), "text/plain");
  EXPECT_EQ(first.at("modified").to_number<int64_t>(), found.entry->modified);
  EXPECT_EQ(text_at(first, "access"), "everyone");
  EXPECT_EQ(text_at(first, "principal"), "tester");
  EXPECT_EQ(text_at(first.at("version").as_object(), "stamp"), std::to_string(found.version.stamp));
  EXPECT_EQ(text_at(first.at("version").as_object(), "node"), to_string(found.version.node));
}

TEST(ServePathsApi, AnEmptyTenantHasAnEmptyListing) {
  Operating serving;
  ASSERT_SERVES(serving, "acme");
  const auto got = serving.list(acme);
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  EXPECT_TRUE(paths_of(got).empty());
}

TEST(ServePathsApi, ListsUnderADirectoryAndNoSiblingOfIt) {
  Operating serving;
  ASSERT_SERVES(serving, "acme");
  serving.put({"/builds/1", "/builds/2/x", "/buildsother", "/caf%C3%A9/menu"});
  EXPECT_EQ(paths_of(serving.list(acme + "?under=/builds/")), (std::vector<std::string>{"/builds/1", "/builds/2/x"}));
  // The path as a request carries it, its own escapes escaped again in the query, in any spelling.
  EXPECT_EQ(paths_of(serving.list(acme + "?under=%2Fcaf%25c3%25a9%2F")), (std::vector<std::string>{"/caf%C3%A9/menu"}));
}

TEST(ServePathsApi, AKeySeesWhatItsScopeCoversAndNoMore) {
  Operating serving;
  ASSERT_SERVES(serving, "acme");
  serving.put({"/builds/1", "/other"});
  EXPECT_EQ(paths_of(serving.list(acme + "?under=/builds/", ci_key)), (std::vector<std::string>{"/builds/1"}));
  for (const std::string under : {"", "?under=/", "?under=/buildsother/", "?under=/builds/../"}) {
    const auto got = serving.list(acme + under, ci_key);
    EXPECT_EQ(got.result_int(), 403u) << under;
    EXPECT_NE(field(got, Field::www_authenticate).find("insufficient_scope"), std::string::npos) << under;
  }
}

TEST(ServePathsApi, ATenantThatIsNotThereIsAnsweredAsAKeyThatOpensNothing) {
  Operating serving;
  ASSERT_SERVES(serving, "acme");
  ASSERT_SERVES(serving, "other");
  const auto wrong = serving.list(acme, bearer("root", 9));
  ASSERT_EQ(wrong.result_int(), 401u);
  for (const std::string tenant : {"nobody", "NOT-AN-ID", "%2e%2e%2f", "a%00b"}) {
    const auto got = serving.list("/api/v1/tenants/" + tenant + "/paths");
    if (tenant == "a%00b" && got.result_int() == 400u) continue;  // the server may refuse the target itself
    EXPECT_EQ(got.result_int(), 401u) << tenant;
    EXPECT_EQ(got.body(), wrong.body()) << tenant;
    EXPECT_EQ(field(got, Field::www_authenticate), field(wrong, Field::www_authenticate)) << tenant;
  }
  // Without a key; and with another tenant's, though its id and secret are the same.
  EXPECT_EQ(serving.list(acme, "").result_int(), 401u);
  EXPECT_EQ(serving.list("/api/v1/tenants/nobody/paths", "").result_int(), 401u);
  EXPECT_EQ(serving.list(acme, root_key + root_key).result_int(), 400u);
}

TEST(ServePathsApi, APageAtATimeUntilThereIsNoNext) {
  NamespaceOptions options;
  options.page_operations = 2;
  Operating serving(keyed({{"acme", 100}}), options);
  ASSERT_SERVES(serving, "acme");
  serving.put({"/d/1", "/d/2", "/d/3", "/d/4", "/d/5", "/e"});
  ASSERT_EQ(serving.cluster.remove("acme", "/d/3").outcome, WriteOutcome::committed);

  std::vector<std::string> all;
  std::string after;
  for (int page = 0; page < 10; ++page) {
    const auto got = serving.list(acme + "?under=/d/" + after);
    ASSERT_EQ(got.result_int(), 200u) << got.body();
    const auto some = paths_of(got);
    EXPECT_LE(some.size(), 2u);
    all.insert(all.end(), some.begin(), some.end());
    const auto whole = object_of(got);
    if (!whole.contains("next")) break;
    after = "&cursor=" + text_at(whole, "next");
  }
  EXPECT_EQ(all, (std::vector<std::string>{"/d/1", "/d/2", "/d/4", "/d/5"}));
}

TEST(ServePathsApi, RefusesAQueryItDoesNotUnderstand) {
  Operating serving;
  ASSERT_SERVES(serving, "acme");
  // A cursor as the listing gives one: of a place, under the directory it was read in.
  const auto cursor = [](const std::string& under, const std::string& place) {
    ListingQuery asked;
    asked.under = under;
    return listing_cursor(asked, place);
  };
  for (const std::string& query : {
           std::string("?under=/a"),                                          // not a directory
           std::string("?under="),                                            // no path
           std::string("?under=a/"),                                          // no leading slash
           std::string("?under=/../"),                                        // above the root
           std::string("?under=/a//"),                                        // an empty segment
           std::string("?under=/a/&under=/b/"),                               // twice
           std::string("?undr=/a/"),                                          // not a name known
           std::string("?cursor="),                                           // no cursor
           std::string("?cursor=!!"),                                         // not base64url
           "?under=/a/&cursor=" + cursor("/a/", "/b/1"),                      // a place outside what is listed
           "?under=/b/&cursor=" + cursor("/a/", "/a/1"),                      // read under another directory
           "?cursor=" + cursor("/", "/a/../b"),                               // not a key
           "?cursor=" + cursor("/", "/" + std::string(path_max_bytes, 'a')),  // longer than any key
       }) {
    EXPECT_EQ(serving.list(acme + query).result_int(), 400u) << query.substr(0, 60);
  }
  EXPECT_EQ(serving.list(acme + "?under=/a/&cursor=" + cursor("/a/", "/a/1")).result_int(), 200u);
}

TEST(ServePathsApi, ShowsAPathThatHoldsNoEntry) {
  Operating serving;
  ASSERT_SERVES(serving, "acme");
  // Written beside the namespace, which has the space open already.
  const auto space = call<dagda::SpaceOpened>(serving.cluster.world, [&](auto executor, auto done) {
    serving.cluster.stores.api(0).registers().open(paths_space("acme"), Context::Registers::defaults(), deadline, executor, done);
  });
  ASSERT_TRUE(space);
  serving.cluster.commit(0, space->space, {RegisterOp::put("/garbage", bytes("garbage"))});
  ASSERT_TRUE(serving.cluster.counts("acme", 1));
  const auto got = serving.list(acme);
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  ASSERT_EQ(paths_of(got), (std::vector<std::string>{"/garbage"}));
  const auto whole = object_of(got);
  const auto& item = whole.at("paths").as_array().at(0).as_object();
  EXPECT_FALSE(text_at(item, "unreadable").empty());
  EXPECT_TRUE(item.contains("version"));
  EXPECT_FALSE(item.contains("length"));
}

TEST(ServePathsApi, IsA503WhileTheTenantsOrThePathsAreNotHere) {
  Operating none(nullptr);
  auto got = none.list(acme);
  EXPECT_EQ(got.result_int(), 503u);
  EXPECT_FALSE(field(got, Field::retry_after).empty());

  // In force, its space not yet open: the namespace was never told of it.
  Operating serving(keyed({{"acme", 10}}));
  serving.current = keyed({{"acme", 10}, {"late", 10}});
  got = serving.list("/api/v1/tenants/late/paths");
  EXPECT_EQ(got.result_int(), 503u);
  EXPECT_FALSE(field(got, Field::retry_after).empty());

  ASSERT_SERVES(serving, "acme");
  serving.api->stop();
  EXPECT_EQ(serving.list(acme).result_int(), 503u);
}

TEST(ServePathsApi, AnswersHeadAsGetAndRefusesAnotherMethod) {
  Operating serving;
  ASSERT_SERVES(serving, "acme");
  const auto head = serving.list(acme, root_key, "HEAD");
  EXPECT_EQ(head.result_int(), 200u);
  EXPECT_TRUE(head.body().empty());
  EXPECT_EQ(serving.list(acme, root_key, "DELETE").result_int(), 405u);
}

// The document is checked against the answers, so that one cannot change without the other.
TEST(ServePathsApi, TheDocumentDescribesWhatIsAnswered) {
  Operating serving;
  ASSERT_SERVES(serving, "acme");
  serving.put({"/a"});
  const auto got = serving.list("/api/v1/openapi.json", "");
  ASSERT_EQ(got.result_int(), 200u);
  EXPECT_EQ(field(got, Field::content_type), "application/json");
  const auto document = object_of(got);
  EXPECT_EQ(document, paths_api_document());
  EXPECT_TRUE(text_at(document, "openapi").starts_with("3.1."));
  EXPECT_EQ(text_at(document.at("info").as_object(), "version"), aonbharr::version);

  const auto& paths = document.at("paths").as_object();
  ASSERT_TRUE(paths.contains("/api/v1/openapi.json"));
  ASSERT_TRUE(paths.contains("/api/v1/tenants/{tenant}/paths"));
  const auto& get = paths.at("/api/v1/tenants/{tenant}/paths").at("get").as_object();
  std::vector<std::string> names;
  for (const auto& parameter : get.at("parameters").as_array()) names.push_back(text_at(parameter.as_object(), "name"));
  EXPECT_EQ(names, (std::vector<std::string>{"tenant", "under", "after"}));
  for (const std::string status : {"200", "400", "401", "403", "503"}) EXPECT_TRUE(get.at("responses").as_object().contains(status)) << status;

  const auto& schemas = document.at("components").at("schemas").as_object();
  const auto fits = [&](const json::object& value, const std::string& schema) {
    const auto& shape = schemas.at(schema).as_object();
    for (const auto& [name, unused] : value) EXPECT_TRUE(shape.at("properties").as_object().contains(name)) << schema << " does not document " << name;
    for (const auto& name : shape.at("required").as_array()) EXPECT_TRUE(value.contains(name.as_string())) << schema << " promises " << name;
  };
  const auto listing = object_of(serving.list(acme));
  fits(listing, "Listing");
  fits(listing.at("paths").as_array().at(0).as_object(), "Path");
  fits(listing.at("paths").as_array().at(0).at("version").as_object(), "Version");
}
