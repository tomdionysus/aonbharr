//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The admin API's own resources over an HTTP connection held in memory, against Tir Admin's contract
// (../tir-admin/docs/admin-api.md: "Authentication", "Errors", "Lists", "Every request and answer"),
// aonbharr/admin/openapi.json, and the note TODO/2026-12-14-admin-api.md ("The listing, decided"):
// one directory a page, its subdirectories once each, only with the route's scope. These restate the
// cases of the paths API it replaces (serve_paths_api_test.cpp), whose listing it took over.
// RFC 6750 3 (the challenge); RFC 9110 9.1 (HEAD wherever GET is); OpenAPI 3.1 4.8.

#include <gtest/gtest.h>

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/path.h"
#include "aonbharr/serve/admin_api.h"
#include "aonbharr/serve/listing_query.h"
#include "aonbharr/test/fixtures/keys.h"
#include "aonbharr/test/fixtures/serving.h"
#include "aonbharr/version.h"

namespace {

using namespace aonbharr::names;
using namespace aonbharr::names::test;
using namespace aonbharr::serve;
using namespace aonbharr::serve::test;

const std::string acme = "/api/v1/tenants/acme/paths";
const std::string reader = "Authorization: Bearer reader\r\n";
const std::string admin = "Authorization: Bearer admin\r\n";
const std::string nobody = "Authorization: Bearer scopeless\r\n";

// Grants the scopes its tokens name; any other token resolves to nothing.
class GrantingCheck final : public AdminCheck {
 public:
  std::optional<Caller> check(const dannan::http::Request& head) const override {
    const auto field = head[boost::beast::http::field::authorization];
    const std::map<std::string, std::vector<std::string>> tokens{
        {"Bearer reader", {std::string(read_scope)}},
        {"Bearer admin", {std::string(read_scope), std::string(admin_scope)}},
        {"Bearer scopeless", {}},
    };
    const auto found = tokens.find(std::string(field));
    if (found == tokens.end()) return std::nullopt;
    return Caller{found->first.substr(7), std::nullopt, found->second};
  }
};

class Administering : public HttpServing {
 public:
  explicit Administering(std::shared_ptr<const Tenants> given = keyed({{"acme", 100}, {"other", 100}}), NamespaceOptions options = {},
                         AdminOptions admin_options = {})
      : HttpServing(std::move(given), 1, options) {
    api = std::make_unique<AdminApi>(
        *cluster.names, [this] { return current; }, check, admin_options, cluster.world.io.get_executor(), dannan::status::ScopedLogger(log, "aonbharr.admin"));
    dannan::http::Router router;
    api->add_routes(router);
    start(std::move(router), admin_core_error);
  }
  ~Administering() {
    shut();
    api->stop();
  }

  Answer ask_as(const std::string& target, const std::string& fields = reader, const std::string& method = "GET") {
    const auto got = exchange(connect(), method + " " + target + " HTTP/1.1\r\nHost: node.example\r\n" + fields + "\r\n");
    EXPECT_TRUE(got) << target;
    return got.value_or(Answer{});
  }
  void put(const std::vector<std::string>& paths, const std::string& tenant = "acme") {
    const auto entry = cluster.entry("hello");
    for (const auto& path : paths) ASSERT_EQ(cluster.put(tenant, path, entry).outcome, WriteOutcome::committed) << path;
  }

  GrantingCheck check;
  std::unique_ptr<AdminApi> api;
};

std::vector<std::string> paths_of(const Answer& answer) {
  std::vector<std::string> out;
  const auto got = object_of(answer);
  const auto* items = got.if_contains("items");
  EXPECT_TRUE(items && items->is_array()) << answer.body();
  if (items && items->is_array())
    for (const auto& item : items->as_array()) out.push_back(text_at(item.as_object(), "path"));
  return out;
}

// The contract's error: its status, its code, the envelope alone and no-store.
void expect_error(const Answer& got, unsigned status, const std::string& code, const std::string& context = {}) {
  EXPECT_EQ(got.result_int(), status) << context << " " << got.body();
  EXPECT_EQ(field(got, Field::cache_control), "no-store") << context;
  EXPECT_EQ(field(got, Field::content_type), "application/json") << context;
  const auto whole = object_of(got);
  EXPECT_EQ(whole.size(), 1u) << context << " " << got.body();
  const auto* error = whole.if_contains("error");
  ASSERT_TRUE(error && error->is_object()) << context << " " << got.body();
  EXPECT_EQ(text_at(error->as_object(), "code"), code) << context;
  EXPECT_FALSE(text_at(error->as_object(), "message").empty()) << context;
  EXPECT_EQ(error->as_object().size(), 2u) << context;
}

// Every page of a listing, followed by its `next` until it is null.
std::vector<std::string> every_page(Administering& serving, const std::string& target, std::size_t most, int pages = 10) {
  std::vector<std::string> all;
  std::string cursor;
  for (int page = 0; page < pages; ++page) {
    const auto got = serving.ask_as(target + cursor);
    EXPECT_EQ(got.result_int(), 200u) << got.body();
    const auto some = paths_of(got);
    EXPECT_LE(some.size(), most);
    all.insert(all.end(), some.begin(), some.end());
    const auto whole = object_of(got);
    if (!whole.contains("next") || whole.at("next").is_null()) return all;
    cursor = "&cursor=" + text_at(whole, "next");
  }
  ADD_FAILURE() << "no last page in " << pages;
  return all;
}

#define ASSERT_SERVES(serving, tenant) ASSERT_TRUE((serving).cluster.serves(tenant)) << (serving).cluster.describe(tenant)

}  // namespace

TEST(ServeAdminApi, ListsADirectoryWithWhatEachFileServes) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  ASSERT_SERVES(serving, "other");
  serving.put({"/b", "/a.txt"});
  serving.put({"/secret"}, "other");
  const auto got = serving.ask_as(acme);
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  EXPECT_EQ(field(got, Field::content_type), "application/json");
  EXPECT_EQ(field(got, Field::cache_control), "no-store");
  EXPECT_EQ(paths_of(got), (std::vector<std::string>{"/a.txt", "/b"}));

  const auto whole = object_of(got);
  EXPECT_EQ(whole.size(), 2u) << got.body();
  ASSERT_TRUE(whole.contains("next"));
  EXPECT_TRUE(whole.at("next").is_null());
  const auto& first = whole.at("items").as_array().at(0).as_object();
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

TEST(ServeAdminApi, AnEmptyTenantHasAnEmptyListing) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  const auto got = serving.ask_as(acme);
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  EXPECT_TRUE(paths_of(got).empty());
  EXPECT_TRUE(object_of(got).at("next").is_null());
}

TEST(ServeAdminApi, ListsOneDirectoryEachSubdirectoryOnceAndNoSibling) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  serving.put({"/builds/1", "/builds/2/x", "/builds/2/y/z", "/builds/3", "/buildsother", "/caf%C3%A9/menu"});
  EXPECT_EQ(paths_of(serving.ask_as(acme + "?under=/builds/")), (std::vector<std::string>{"/builds/1", "/builds/2/", "/builds/3"}));
  EXPECT_EQ(paths_of(serving.ask_as(acme)), (std::vector<std::string>{"/builds/", "/buildsother", "/caf%C3%A9/"}));
  // The path as a request carries it, its own escapes escaped again in the query, in any spelling.
  EXPECT_EQ(paths_of(serving.ask_as(acme + "?under=%2Fcaf%25c3%25a9%2F")), (std::vector<std::string>{"/caf%C3%A9/menu"}));

  // A directory is no register: its path, and nothing else.
  const auto whole = object_of(serving.ask_as(acme + "?under=/builds/"));
  const auto& directory = whole.at("items").as_array().at(1).as_object();
  EXPECT_EQ(directory.size(), 1u);
  EXPECT_EQ(text_at(directory, "path"), "/builds/2/");
}

TEST(ServeAdminApi, OnlyACredentialWithTheScopeReads) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  serving.put({"/builds/1"});
  EXPECT_EQ(paths_of(serving.ask_as(acme, admin)), (std::vector<std::string>{"/builds/"}));
  // None, one that does not resolve, and an upload key, which opens no admin route.
  for (const std::string& fields : {std::string(), std::string("Authorization: Bearer stranger\r\n"), root_key}) {
    const auto got = serving.ask_as(acme, fields);
    expect_error(got, 401u, "unauthorized", fields);
    EXPECT_EQ(field(got, Field::www_authenticate), "Bearer realm=\"aonbharr\"") << fields;
  }
  expect_error(serving.ask_as(acme, nobody), 403u, "forbidden");
  expect_error(serving.ask_as("/api/v1/openapi.json", nobody), 403u, "forbidden");
}

TEST(ServeAdminApi, ATenantThatIsNotThereIsNotFoundAndOnlyToACaller) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  ASSERT_SERVES(serving, "other");
  for (const std::string tenant : {"nobody", "NOT-AN-ID", "%2e%2e%2f", "a%00b"}) {
    const auto target = "/api/v1/tenants/" + tenant + "/paths";
    const auto got = serving.ask_as(target);
    if (tenant == "a%00b" && got.result_int() == 400u) continue;  // the server may refuse the target itself
    expect_error(got, 404u, "not_found", tenant);
    // Without a credential, whether it is there is not told.
    expect_error(serving.ask_as(target, ""), 401u, "unauthorized", tenant);
  }
}

TEST(ServeAdminApi, APageAtATimeUntilThereIsNoNext) {
  NamespaceOptions options;
  options.page_operations = 2;
  Administering serving(keyed({{"acme", 100}}), options);
  ASSERT_SERVES(serving, "acme");
  serving.put({"/d/1", "/d/2", "/d/3", "/d/4", "/d/5", "/d/s/1", "/d/s/2", "/d/s/3", "/d/t", "/e"});
  ASSERT_EQ(serving.cluster.remove("acme", "/d/3").outcome, WriteOutcome::committed);
  const std::vector<std::string> expected{"/d/1", "/d/2", "/d/4", "/d/5", "/d/s/", "/d/t"};
  EXPECT_EQ(every_page(serving, acme + "?under=/d/&limit=2", 2), expected);
  // A page larger than the namespace's: it reads on until the page is full.
  EXPECT_EQ(paths_of(serving.ask_as(acme + "?under=/d/&limit=1000")), expected);
}

TEST(ServeAdminApi, APageStopsShortAtItsVisitsAndGoesOn) {
  AdminOptions bounded;
  bounded.listing_visits = 3;
  Administering serving(keyed({{"acme", 100}}), {}, bounded);
  ASSERT_SERVES(serving, "acme");
  serving.put({"/a.css", "/b.txt", "/c.css", "/d.css", "/e.txt", "/f.css", "/g.css", "/h.txt"});
  // Three keys visited a page, and only what the filter keeps of them.
  const auto first = serving.ask_as(acme + "?q=.txt");
  ASSERT_EQ(first.result_int(), 200u) << first.body();
  EXPECT_EQ(paths_of(first), (std::vector<std::string>{"/b.txt"}));
  EXPECT_TRUE(object_of(first).at("next").is_string());
  EXPECT_EQ(every_page(serving, acme + "?q=.txt", 3), (std::vector<std::string>{"/b.txt", "/e.txt", "/h.txt"}));
}

TEST(ServeAdminApi, FiltersAndSearchesTheWholeDirectory) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  auto page = serving.cluster.entry("<p>hello</p>");
  page.media_type = "text/html";
  ASSERT_EQ(serving.cluster.put("acme", "/index.html", page).outcome, WriteOutcome::committed);
  serving.put({"/notes.txt", "/Readme.TXT", "/sub/x"});
  EXPECT_EQ(paths_of(serving.ask_as(acme + "?filter%5Bmedia_type%5D=text/html")), (std::vector<std::string>{"/index.html"}));
  EXPECT_EQ(paths_of(serving.ask_as(acme + "?filter[media_type]=text/html,text/plain&filter[length][gt]=5")), (std::vector<std::string>{"/index.html"}));
  EXPECT_EQ(paths_of(serving.ask_as(acme + "?q=readme")), (std::vector<std::string>{"/Readme.TXT"}));
  // A directory has only its path to be searched, and passes no filter on another field.
  EXPECT_EQ(paths_of(serving.ask_as(acme + "?q=sub")), (std::vector<std::string>{"/sub/"}));
  EXPECT_EQ(paths_of(serving.ask_as(acme + "?filter[access]=everyone")), (std::vector<std::string>{"/Readme.TXT", "/index.html", "/notes.txt"}));
}

TEST(ServeAdminApi, RefusesAQueryItDoesNotUnderstand) {
  Administering serving;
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
           std::string("?limit=0"),                                           // not a whole number from 1
           std::string("?filter[colour]=red"),                                // no such field
           "?under=/a/&cursor=" + cursor("/a/", "/b/1"),                      // a place outside what is listed
           "?under=/b/&cursor=" + cursor("/a/", "/a/1"),                      // read under another directory
           "?q=x&cursor=" + cursor("/", "/a"),                                // read without the search
           "?cursor=" + cursor("/", "/a/../b"),                               // not a key
           "?cursor=" + cursor("/", "/" + std::string(path_max_bytes, 'a')),  // longer than any key
       }) {
    expect_error(serving.ask_as(acme + query), 400u, "invalid", query.substr(0, 60));
  }
  // Another order is the store's to give (Dagda, G10), and the refusal says so.
  for (const std::string sort : {"-path", "modified", "length,path"}) {
    const auto got = serving.ask_as(acme + "?sort=" + sort);
    expect_error(got, 400u, "invalid", sort);
    EXPECT_NE(got.body().find("G10"), std::string::npos) << sort;
  }
  EXPECT_EQ(serving.ask_as(acme + "?under=/a/&cursor=" + cursor("/a/", "/a/1")).result_int(), 200u);
  EXPECT_EQ(serving.ask_as(acme + "?sort=path&limit=5000").result_int(), 200u);
}

TEST(ServeAdminApi, ShowsAPathThatHoldsNoEntry) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  // Written beside the namespace, which has the space open already.
  const auto space = call<dagda::SpaceOpened>(serving.cluster.world, [&](auto executor, auto done) {
    serving.cluster.stores.api(0).registers().open(paths_space("acme"), Context::Registers::defaults(), deadline, executor, done);
  });
  ASSERT_TRUE(space);
  serving.cluster.commit(0, space->space, {RegisterOp::put("/garbage", bytes("garbage"))});
  ASSERT_TRUE(serving.cluster.counts("acme", 1));
  const auto got = serving.ask_as(acme);
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  ASSERT_EQ(paths_of(got), (std::vector<std::string>{"/garbage"}));
  const auto whole = object_of(got);
  const auto& item = whole.at("items").as_array().at(0).as_object();
  EXPECT_FALSE(text_at(item, "unreadable").empty());
  EXPECT_TRUE(item.contains("version"));
  EXPECT_FALSE(item.contains("length"));
}

TEST(ServeAdminApi, IsA503WhileTheTenantsOrThePathsAreNotHere) {
  Administering none(nullptr);
  auto got = none.ask_as(acme);
  expect_error(got, 503u, "busy");
  EXPECT_FALSE(field(got, Field::retry_after).empty());

  // In force, its space not yet open: the namespace was never told of it.
  Administering serving(keyed({{"acme", 10}}));
  serving.current = keyed({{"acme", 10}, {"late", 10}});
  got = serving.ask_as("/api/v1/tenants/late/paths");
  expect_error(got, 503u, "unavailable");
  EXPECT_FALSE(field(got, Field::retry_after).empty());

  ASSERT_SERVES(serving, "acme");
  serving.api->stop();
  expect_error(serving.ask_as(acme), 503u, "busy");
}

TEST(ServeAdminApi, AnswersHeadAsGetAndAnythingElseIsNotFound) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  const auto head = serving.ask_as(acme, reader, "HEAD");
  EXPECT_EQ(head.result_int(), 200u);
  EXPECT_TRUE(head.body().empty());
  expect_error(serving.ask_as(acme, reader, "DELETE"), 404u, "not_found", "DELETE");
  expect_error(serving.ask_as("/api/v1/nothing"), 404u, "not_found", "no route");
  // The core's own refusals are the envelope too.
  const auto padded = serving.ask_as(acme, reader + "X-Long: " + std::string(32 * 1024, 'x') + "\r\n");
  expect_error(padded, 431u, "invalid", "a head past its bound");
}

// The document is checked against the answers, so that one cannot change without the other.
TEST(ServeAdminApi, TheDocumentDescribesWhatIsAnswered) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  serving.put({"/a", "/d/b"});
  expect_error(serving.ask_as("/api/v1/openapi.json", ""), 401u, "unauthorized");
  const auto got = serving.ask_as("/api/v1/openapi.json");
  ASSERT_EQ(got.result_int(), 200u);
  EXPECT_EQ(field(got, Field::content_type), "application/json");
  EXPECT_EQ(field(got, Field::cache_control), "no-store");
  const auto document = object_of(got);
  EXPECT_EQ(document, admin_document());
  EXPECT_TRUE(text_at(document, "openapi").starts_with("3.1."));
  EXPECT_EQ(text_at(document.at("info").as_object(), "version"), aonbharr::version);

  const auto& paths = document.at("paths").as_object();
  ASSERT_TRUE(paths.contains("/openapi.json"));
  ASSERT_TRUE(paths.contains("/tenants/{tenant}/paths"));
  const auto& get = paths.at("/tenants/{tenant}/paths").at("get").as_object();
  EXPECT_EQ(text_at(get, "x-scope"), read_scope);
  std::vector<std::string> names;
  for (const auto& parameter : get.at("parameters").as_array()) {
    const auto& each = parameter.as_object();
    if (each.contains("name")) {
      names.push_back(text_at(each, "name"));
    } else {
      const auto ref = text_at(each, "$ref");
      names.push_back(ref.substr(ref.rfind('/') + 1));
    }
  }
  EXPECT_EQ(names, (std::vector<std::string>{"under", "limit", "cursor", "sort", "filter", "q"}));

  const auto& schemas = document.at("components").at("schemas").as_object();
  const auto fits = [&](const json::object& value, const json::object& shape, const std::string& what) {
    for (const auto& [name, unused] : value) EXPECT_TRUE(shape.at("properties").as_object().contains(name)) << what << " does not document " << name;
    for (const auto& name : shape.at("required").as_array()) EXPECT_TRUE(value.contains(name.as_string())) << what << " promises " << name;
  };
  const auto listing = object_of(serving.ask_as(acme));
  fits(listing, get.at("responses").at("200").at("content").at("application/json").at("schema").as_object(), "the page");
  const auto& items = listing.at("items").as_array();
  ASSERT_EQ(items.size(), 2u);
  fits(items.at(0).as_object(), schemas.at("PathItem").as_object(), "a file");
  fits(items.at(0).at("version").as_object(), schemas.at("Version").as_object(), "a version");
  // A directory's item promises only its path.
  const auto& directory = items.at(1).as_object();
  EXPECT_EQ(text_at(directory, "path"), "/d/");
  for (const auto& [name, unused] : directory) EXPECT_TRUE(schemas.at("PathItem").at("properties").as_object().contains(name)) << name;
  const auto& requires_of = schemas.at("PathItem").as_object();
  EXPECT_EQ(requires_of.at("required").as_array(), (json::array{"path"}));

  const auto error = object_of(serving.ask_as(acme, nobody));
  fits(error, schemas.at("Error").as_object(), "an error");
  fits(error.at("error").as_object(), schemas.at("Error").at("properties").at("error").as_object(), "an error's detail");
}
