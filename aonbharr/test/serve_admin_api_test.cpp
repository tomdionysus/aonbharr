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
// eleven cases of the paths API it replaced, whose listing it took over. And of the writes ("The
// tenant writes, decided"): a tenant is added (201) or its settings changed whole (200) only by
// `aonbharr:admin`, answered with its strong ETag; each of the intake's outcomes is its status; a PUT
// needs If-Match (428); a body that is not a NewTenant or TenantSettings asks nothing (400).
// RFC 9110 13.1.1 (If-Match), 15.5.13 (412), 8.8.3 (a strong tag); RFC 6585 3 (428).
// RFC 6750 3 (the challenge); RFC 9110 9.1 (HEAD wherever GET is); OpenAPI 3.1 4.8.

#include <gtest/gtest.h>

#include <algorithm>
#include <boost/asio/post.hpp>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "aonbharr/names/path.h"
#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_intake.h"
#include "aonbharr/serve/admin_api.h"
#include "aonbharr/serve/cache_control.h"
#include "aonbharr/serve/listing_query.h"
#include "aonbharr/test/fixtures/keys.h"
#include "aonbharr/test/fixtures/serving.h"
#include "aonbharr/version.h"
#include "dannan/admin/api.h"
#include "dannan/admin/common.h"
#include "dannan/admin/lists.h"
#include "dannan/admin/sign_on.h"
#include "dannan/identity/signing.h"
#include "dannan/test/fixtures/stepped_time.h"
#include "lugh/client/admin_verifier.h"
#include "lugh/client/testing.h"
#include "lugh/client/verifier.h"

namespace {

using namespace aonbharr::names;
using namespace aonbharr::names::test;
using namespace aonbharr::serve;
using namespace aonbharr::serve::test;

const std::string acme = "/api/v1/tenants/acme/paths";
const std::string reader = "Authorization: Bearer reader\r\n";
const std::string admin = "Authorization: Bearer admin\r\n";
const std::string admin_alone = "Authorization: Bearer admin-alone\r\n";
const std::string nobody = "Authorization: Bearer scopeless\r\n";
const std::string tenants_route = "/api/v1/tenants";
const std::string console = "https://console.example";

// Grants the scopes its tokens name; any other token resolves to nobody. While `failing`, it cannot
// say, as when an issuer is out of reach.
class GrantingVerifier final : public dannan::admin::Verifier {
 public:
  void verify(std::string credential, boost::asio::any_io_executor executor, std::function<void(dannan::admin::Verdict)> done) override {
    const std::map<std::string, std::vector<std::string>> tokens{
        {"reader", {std::string(read_scope)}},
        {"admin", {std::string(read_scope), std::string(admin_scope)}},
        {"admin-alone", {std::string(admin_scope)}},
        {"scopeless", {}},
    };
    using Kind = dannan::admin::Verdict::Kind;
    dannan::admin::Verdict verdict;
    const auto found = tokens.find(credential);
    if (failing) {
      verdict.kind = Kind::failed;
      verdict.why = "the issuer is out of reach";
    } else if (found != tokens.end()) {
      verdict.kind = Kind::resolved;
      verdict.principal.subject = found->first;
      verdict.principal.scopes = found->second;
    }
    boost::asio::post(executor, [done = std::move(done), verdict = std::move(verdict)]() mutable { done(std::move(verdict)); });
  }

  bool failing = false;
};

// Stands in for the intake: keeps what it is asked, and answers what the case sets, posted; while
// `holding`, not until the case calls release().
struct FakeIntake {
  std::vector<TenantWrite> asked;
  std::function<TenantWritten(const TenantWrite&)> answer = [](const TenantWrite& write) {
    return TenantWritten{TenantWritten::Outcome::made, {}, encode(write.record)};
  };

  RequestWrite request() {
    return [this](TenantWrite write, boost::asio::any_io_executor executor, std::function<void(TenantWritten)> done) {
      auto written = answer(write);
      asked.push_back(std::move(write));
      auto tell = [executor, done = std::move(done), written = std::move(written)] { boost::asio::post(executor, [done, written] { done(written); }); };
      if (!holding) return tell();
      held.push_back(std::move(tell));
    };
  }
  void release() {
    for (const auto& tell : std::exchange(held, {})) tell();
  }

  bool holding = false;
  std::vector<std::function<void()>> held;
};

class Administering : public HttpServing {
 public:
  explicit Administering(std::shared_ptr<const Tenants> given = keyed({{"acme", 100}, {"other", 100}}), NamespaceOptions options = {},
                         AdminOptions admin_options = {}, dannan::admin::Verifier* asked = nullptr)
      : HttpServing(std::move(given), 1, options) {
    api = std::make_unique<AdminApi>(
        *cluster.names, [this] { return current; }, [this] { return not_loaded; }, intake.request(), admin_options,
        dannan::status::ScopedLogger(log, "aonbharr.admin"));
    dannan::admin::ApiOptions common;
    common.service = "aonbharr";
    common.version = aonbharr::version;
    common.cors_origins = {console};
    common.schemas = admin_schemas();
    kit = std::make_unique<dannan::admin::Api>(common, asked ? *asked : verifier, cluster.time, wall, cluster.world.io.get_executor(),
                                               dannan::status::ScopedLogger(log, "admin"));
    api->add_routes(*kit);
    // The fixed routes, as the root has them.
    dannan::admin::CommonOptions fixed;
    fixed.cluster_id = "the-cluster";
    fixed.node_id = "a-node";
    fixed.version = aonbharr::version;
    routes = std::make_unique<dannan::admin::Common>(
        fixed, *kit, cluster.time, [this] { return ready; }, [] { return std::vector<dannan::admin::Check>{{"store", true, std::nullopt}}; }, members, nullptr);
    dannan::http::Router router;
    kit->install(router);
    start(std::move(router), kit->error_body());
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

  Answer send(const std::string& method, const std::string& target, const std::string& body, const std::string& fields = admin) {
    const auto got = exchange(connect(), method + " " + target + " HTTP/1.1\r\nHost: node.example\r\n" + fields +
                                             "Content-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
    EXPECT_TRUE(got) << method << " " << target;
    return got.value_or(Answer{});
  }
  std::string tag(const std::string& tenant) { return field(ask_as("/api/v1/tenants/" + tenant), Field::etag); }

  GrantingVerifier verifier;
  dannan::test::SteppedWall wall;
  FakeIntake intake;
  std::string not_loaded = "the tenants are not loaded yet: node-3 has not answered";
  dannan::admin::Readiness ready;
  const dannan::admin::ListSpec<dannan::admin::ClusterMember> members_spec = dannan::admin::cluster_spec();
  dannan::admin::VectorSource<dannan::admin::ClusterMember> members{
      members_spec, [] { return std::vector<dannan::admin::ClusterMember>{{"a-node", "node.example:7452", "up", aonbharr::version}}; }};
  std::unique_ptr<dannan::admin::Api> kit;
  std::unique_ptr<dannan::admin::Common> routes;
  std::unique_ptr<AdminApi> api;
};

// Lugh's tokens beside the configured ones, as the root puts them together: the audience and the scopes'
// prefix are the service's name (Lugh's docs/admin-verifier.md). A token for another service or past its
// time names nobody (401), one without the scope is 403, and one whose issuer's keys are not read yet is
// 503 and never 401, which would send its bearer to sign on again.
TEST(AdminApi, LughsTokensAreTakenBesideTheConfiguredOnes) {
  const std::string issuer = "https://lugh.example";
  const auto key = dannan::identity::SigningKey::generate(dannan::identity::SigningAlgorithm::es256);
  const dannan::test::SteppedWall now{1'800'000'000'000};
  lugh::client::Verifier checked({issuer}, now);
  lugh::client::AdminVerifier from_lugh(checked, "aonbharr");
  GrantingVerifier configured;
  dannan::admin::FirstOf both(std::vector<dannan::admin::FirstOf::Entry>{{configured, {}}, {from_lugh, {}}});
  const auto bearing = [&](const std::string& audience, const std::string& scope, int64_t until) {
    return "Authorization: Bearer " +
           lugh::client::testing::sign_access_token(
               key, "k1", {{"iss", issuer}, {"sub", "u1"}, {"aud", audience}, {"client_id", "console"}, {"exp", until}, {"jti", "j1"}, {"scope", scope}}) +
           "\r\n";
  };
  const int64_t later = 1'800'000'300;
  const auto good = bearing("aonbharr", "aonbharr:read", later);

  Administering over(keyed({{"acme", 100}}), {}, {}, &both);
  EXPECT_EQ(over.ask_as(tenants_route, good).result_int(), 503u);
  EXPECT_EQ(over.ask_as(tenants_route, reader).result_int(), 200u);

  checked.set_keys(issuer, lugh::client::testing::jwks(key, "k1"));
  EXPECT_EQ(over.ask_as(tenants_route, good).result_int(), 200u);
  EXPECT_EQ(over.ask_as(tenants_route, reader).result_int(), 200u);
  EXPECT_EQ(over.ask_as(tenants_route, bearing("louhi", "aonbharr:read", later)).result_int(), 401u);
  EXPECT_EQ(over.ask_as(tenants_route, bearing("aonbharr", "aonbharr:read", 1'799'999'000)).result_int(), 401u);
  EXPECT_EQ(over.ask_as(tenants_route, bearing("aonbharr", "louhi:read", later)).result_int(), 403u);
  EXPECT_EQ(over.ask_as(tenants_route, "").result_int(), 401u);
}

// A tenant's settings, whole, as the contract's TenantSettings; `id` makes it a NewTenant.
std::string settings_body(const std::string& id = {}, const std::string& durability = "durable", const std::string& cache = "max-age=60") {
  return std::string("{") + (id.empty() ? "" : "\"id\":\"" + id + "\",") + "\"hosts\":[\"b.example\",\"a.example\"],\"durability\":\"" + durability +
         "\",\"entries_max\":5000,\"upload_max\":1048576,\"cache\":\"" + cache +
         "\",\"index\":\"home.html\",\"fallback\":\"/index.html\",\"fallback_except\":[\"/api/\"],"
         "\"headers\":{\"x-frame-options\":\"DENY\"}}";
}

// What settings_body() asks for, as a record.
Tenant settings_record() {
  Tenant out;
  out.hosts = {"a.example", "b.example"};
  out.durability = Durability::durable;
  out.entries_max = 5000;
  out.upload_max = 1048576;
  out.cache.max_age = 60;
  out.index = "home.html";
  out.fallback = "/index.html";
  out.fallback_except = {"/api/"};
  out.headers = {{"x-frame-options", "DENY"}};
  return out;
}

// The settings body with one field taken out.
std::string without(const std::string& name) {
  const std::map<std::string, std::string> fields{
      {"hosts", R"("hosts":["a.example"])"},
      {"durability", R"("durability":"replicated")"},
      {"entries_max", R"("entries_max":1)"},
      {"upload_max", R"("upload_max":1)"},
      {"cache", R"("cache":"")"},
      {"index", R"("index":"")"},
      {"fallback", R"("fallback":"")"},
      {"fallback_except", R"("fallback_except":[])"},
      {"headers", R"("headers":{})"},
  };
  std::string out;
  for (const auto& [key, text] : fields)
    if (key != name) out += (out.empty() ? "" : ",") + text;
  return "{" + out + "}";
}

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
  // Every GET of the kit's too, each to whoever may GET it.
  serving.put({"/a"});
  for (const std::string& target : {tenants_route, tenants_route + "/acme", acme, std::string("/api/v1/openapi.json"), std::string("/api/v1/whoami"),
                                    std::string("/api/v1/cluster"), std::string("/api/v1/node"), std::string("/health"), std::string("/ready")}) {
    const auto get = serving.ask_as(target);
    const auto headed = serving.ask_as(target, reader, "HEAD");
    EXPECT_EQ(get.result_int(), 200u) << target;
    EXPECT_EQ(headed.result_int(), 200u) << target;
    EXPECT_TRUE(headed.body().empty()) << target;
    EXPECT_EQ(field(headed, Field::content_type), field(get, Field::content_type)) << target;
    EXPECT_EQ(field(headed, Field::etag), field(get, Field::etag)) << target;
  }
  expect_error(serving.ask_as("/api/v1/openapi.json", nobody), 403u, "forbidden");
  EXPECT_EQ(serving.ask_as(acme, nobody, "HEAD").result_int(), 403u);
  // The core's own refusals are the envelope too.
  const auto padded = serving.ask_as(acme, reader + "X-Long: " + std::string(dannan::http::ServerOptions{}.header_bytes, 'x') + "\r\n");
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
  const auto served = object_of(got);
  EXPECT_TRUE(text_at(served, "openapi").starts_with("3.1."));
  EXPECT_EQ(text_at(served.at("info").as_object(), "version"), aonbharr::version);

  const auto document = admin_document();
  EXPECT_TRUE(text_at(document, "openapi").starts_with("3.1."));
  EXPECT_EQ(text_at(document.at("info").as_object(), "version"), aonbharr::version);
  const auto& paths = document.at("paths").as_object();
  // The served document names each route of this one, at its scope; what it says of ours is the next case's.
  const auto& served_paths = served.at("paths").as_object();
  for (const auto& [path, methods] : paths) {
    // A path with servers of its own is from the root: /health and /ready.
    const auto whole_path = (methods.as_object().contains("servers") ? "" : "/api/v1") + std::string(path);
    ASSERT_TRUE(served_paths.contains(whole_path)) << whole_path;
    for (const auto& [method, operation] : methods.as_object()) {
      if (!operation.is_object() || !operation.as_object().contains("x-scope")) continue;
      const auto& there = served_paths.at(whole_path).as_object();
      ASSERT_TRUE(there.contains(method)) << whole_path << " " << method;
      const auto& security = there.at(method).at("security").as_array();
      if (operation.at("x-scope").as_string() == "none") {
        EXPECT_TRUE(security.empty()) << whole_path;
        continue;
      }
      ASSERT_EQ(security.size(), 1u) << whole_path << " " << method;
      EXPECT_EQ(security.at(0).at("bearer").at(0).as_string(), operation.at("x-scope").as_string()) << whole_path << " " << method;
    }
  }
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

  // What every service answers alike is the kit's, in the shapes this document promises.
  fits(object_of(serving.ask_as("/health", "")), schemas.at("Health").as_object(), "/health");
  fits(object_of(serving.ask_as("/ready", "")), schemas.at("Ready").as_object(), "/ready");
  fits(object_of(serving.ask_as("/api/v1/whoami")), schemas.at("Whoami").as_object(), "whoami");
  const auto members = object_of(serving.ask_as("/api/v1/cluster"));
  fits(members, schemas.at("Cluster").as_object(), "the cluster");
  ASSERT_EQ(members.at("items").as_array().size(), 1u);
  fits(members.at("items").at(0).as_object(), schemas.at("Member").as_object(), "a member");
  const auto node = object_of(serving.ask_as("/api/v1/node"));
  fits(node, schemas.at("Node").as_object(), "the node");
  ASSERT_EQ(node.at("checks").as_array().size(), 1u);
  fits(node.at("checks").at(0).as_object(), schemas.at("Check").as_object(), "a check");
  serving.ready = {false, "the store is not open"};
  const auto unready = serving.ask_as("/ready", "");
  EXPECT_EQ(unready.result_int(), 503u);
  fits(object_of(unready), schemas.at("Ready").as_object(), "/ready while it is not");

  const auto error = object_of(serving.ask_as(acme, nobody));
  fits(error, schemas.at("Error").as_object(), "an error");
  fits(error.at("error").as_object(), schemas.at("Error").at("properties").at("error").as_object(), "an error's detail");
}

namespace {

// Every reference within `value`, in the order met.
void references_in(const json::value& value, std::vector<std::string>& out) {
  if (value.is_array())
    for (const auto& each : value.as_array()) references_in(each, out);
  if (!value.is_object()) return;
  for (const auto& [name, each] : value.as_object()) {
    if (name == "$ref" && each.is_string())
      out.emplace_back(each.as_string());
    else
      references_in(each, out);
  }
}

// What `reference` names within `document`, or null: "#/" and names joined by '/' (RFC 6901, none escaped here).
const json::value* named_by(const json::object& document, const std::string& reference) {
  if (!reference.starts_with("#/")) return nullptr;
  const json::object* at = &document;
  for (std::size_t from = 2;;) {
    const auto slash = reference.find('/', from);
    const auto* found = at->if_contains(reference.substr(from, slash - from));
    if (!found || slash == std::string::npos) return found;
    if (!found->is_object()) return nullptr;
    at = &found->as_object();
    from = slash + 1;
  }
}

}  // namespace

// A program reads the served document alone: what it says of our routes is what openapi.json says, and
// whatever it refers to is within it (OpenAPI 3.1 4.8.23, the Reference Object).
TEST(ServeAdminApi, TheServedDocumentIsWholeOnItsOwn) {
  AdminOptions bounded;
  bounded.bounds.limit_max = 50;
  bounded.bounds.limit_default = 7;
  Administering serving(keyed({{"acme", 100}}), {}, bounded);
  const auto served = object_of(serving.ask_as("/api/v1/openapi.json"));
  std::vector<std::string> references;
  references_in(json::value(served), references);
  EXPECT_FALSE(references.empty());
  for (const auto& reference : references) EXPECT_TRUE(named_by(served, reference)) << reference << " names nothing in the document";

  const auto document = admin_document();
  const auto& schemas = served.at("components").at("schemas").as_object();
  for (const auto& [name, schema] : document.at("components").at("schemas").as_object()) {
    ASSERT_TRUE(schemas.contains(name)) << name;
    // The shape of an error is the kit's to say.
    if (name != "Error") {
      EXPECT_EQ(schemas.at(name), schema) << name;
    }
  }

  const auto route = [&](const json::object& from, const std::string& path, const std::string& method) {
    return from.at("paths").at(path).at(method).as_object();
  };
  const std::vector<std::tuple<std::string, std::string, std::string, std::vector<std::string>>> ours{
      {"/tenants", "get", "200", {"limit", "cursor", "sort", "filter", "q"}},
      {"/tenants", "post", "201", {}},
      {"/tenants/{tenant}", "get", "200", {"tenant"}},
      {"/tenants/{tenant}", "put", "200", {"tenant", "If-Match"}},
      {"/tenants/{tenant}/paths", "get", "200", {"tenant", "under", "limit", "cursor", "sort", "filter", "q"}},
  };
  for (const auto& [path, method, status, wanted] : ours) {
    const auto what = method + " " + path;
    const auto there = route(served, "/api/v1" + path, method);
    const auto here = route(document, path, method);
    EXPECT_EQ(text_at(there, "summary"), text_at(here, "summary")) << what;
    std::vector<std::string> names;
    if (const auto* parameters = there.if_contains("parameters"))
      for (const auto& parameter : parameters->as_array()) {
        const auto& each = parameter.as_object();
        names.push_back(text_at(each, "name"));
        if (names.back() != "limit") continue;
        // The bounds in force, not openapi.json's; a limit past the most is cut, so none is refused.
        EXPECT_EQ(each.at("schema").at("default").to_number<int>(), 7) << what;
        EXPECT_FALSE(each.at("schema").as_object().contains("maximum")) << what;
        EXPECT_NE(text_at(each, "description").find("50"), std::string::npos) << what;
      }
    EXPECT_EQ(names, wanted) << what;
    EXPECT_EQ(there.contains("requestBody"), here.contains("requestBody")) << what;
    if (here.contains("requestBody") && there.contains("requestBody")) {
      EXPECT_EQ(there.at("requestBody"), here.at("requestBody")) << what;
    }
    ASSERT_TRUE(there.at("responses").as_object().contains(status)) << what;
    EXPECT_EQ(there.at("responses").at(status), here.at("responses").at(status)) << what;
    EXPECT_TRUE(there.at("responses").as_object().contains("default")) << what;
  }
}

// The contract's manifest: a service with no plugin says so, and a console on a listed origin can read it.
TEST(ServeAdminApi, WithNoConsoleModuleTheManifestIsNotFound) {
  Administering serving;
  const auto got = serving.ask_as("/.well-known/tir-admin.json", "Origin: " + console + "\r\n");
  EXPECT_EQ(got.result_int(), 404u) << got.body();
  EXPECT_EQ(text_at(object_of(got).at("error").as_object(), "code"), "not_found");
  EXPECT_EQ(field(got, Field::access_control_allow_origin), console);
  EXPECT_EQ(field(got, Field::cache_control), "no-cache") << "a console looks again";
}

namespace {

std::vector<std::string> ids_of(const Answer& answer) {
  std::vector<std::string> out;
  const auto got = object_of(answer);
  const auto* items = got.if_contains("items");
  EXPECT_TRUE(items && items->is_array()) << answer.body();
  if (items && items->is_array())
    for (const auto& item : items->as_array()) out.push_back(text_at(item.as_object(), "id"));
  return out;
}

// Every page of the tenants, followed by `next` until it is null.
std::vector<std::string> every_tenant(Administering& serving, const std::string& query, std::size_t most) {
  std::vector<std::string> all;
  std::string cursor;
  for (int page = 0; page < 10; ++page) {
    const auto got = serving.ask_as(tenants_route + "?" + query + cursor);
    EXPECT_EQ(got.result_int(), 200u) << got.body();
    const auto some = ids_of(got);
    EXPECT_LE(some.size(), most);
    all.insert(all.end(), some.begin(), some.end());
    const auto whole = object_of(got);
    if (!whole.contains("next") || whole.at("next").is_null()) return all;
    cursor = "&cursor=" + text_at(whole, "next");
  }
  ADD_FAILURE() << "no last page in 10";
  return all;
}

bool by_text(const json::value& a, const json::value& b) { return a.as_string() < b.as_string(); }

}  // namespace

// openapi.json, `/tenants` (GET) and the Tenant and UploadKey schemas; "Lists" (the default order).
TEST(ServeAdminApi, ListsTheTenantsInIdOrderWithTheirSettings) {
  Administering serving(keyed({{"other", 7}, {"acme", 100}}, [](Tenant& tenant) {
    tenant.durability = Durability::durable;
    tenant.cache = CachePolicy{.immutable = true, .max_age = 60};
    tenant.fallback = "/index.html";
    tenant.fallback_except = {"/api"};
    tenant.headers = {{"x-frame-options", "DENY"}};
  }));
  const auto got = serving.ask_as(tenants_route);
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  EXPECT_EQ(field(got, Field::cache_control), "no-store");
  EXPECT_EQ(field(got, Field::content_type), "application/json");
  EXPECT_EQ(ids_of(got), (std::vector<std::string>{"acme", "other"}));
  const auto whole = object_of(got);
  EXPECT_EQ(whole.size(), 2u);
  EXPECT_TRUE(whole.at("next").is_null());

  const auto& acme_item = whole.at("items").as_array().at(0).as_object();
  const auto schemas = admin_document().at("components").at("schemas").as_object();
  json::array names;
  for (const auto& [name, unused] : acme_item) names.emplace_back(name);
  std::sort(names.begin(), names.end(), by_text);
  auto required = schemas.at("Tenant").at("required").as_array();
  std::sort(required.begin(), required.end(), by_text);
  EXPECT_EQ(names, required) << "exactly the Tenant's fields";
  EXPECT_EQ(text_at(acme_item, "id"), "acme");
  EXPECT_EQ(acme_item.at("hosts").as_array(), (json::array{"acme.org"}));
  EXPECT_EQ(text_at(acme_item, "durability"), "durable");
  EXPECT_EQ(acme_item.at("entries_max").to_number<uint64_t>(), 100u);
  EXPECT_EQ(acme_item.at("upload_max").to_number<uint64_t>(), 1u << 20);
  EXPECT_EQ(text_at(acme_item, "cache"), cache_control(CachePolicy{.immutable = true, .max_age = 60}));
  EXPECT_EQ(text_at(acme_item, "index"), "index.html");
  EXPECT_EQ(text_at(acme_item, "fallback"), "/index.html");
  EXPECT_EQ(acme_item.at("fallback_except").as_array(), (json::array{"/api"}));
  EXPECT_EQ(acme_item.at("headers").as_object(), (json::object{{"x-frame-options", "DENY"}}));
  EXPECT_EQ(acme_item.at("upload_keys").as_array(),
            (json::array{json::object{{"id", "ci"}, {"scope", "/builds"}}, json::object{{"id", "root"}, {"scope", "/"}}}))
      << "a key's id and scope, never its verifier";
}

// openapi.json, `/tenants/{tenant}` (GET); the contract: "A read of anything that can change carries a
// strong ETag"; RFC 9110 8.8.1 and 8.8.3 (a strong validator changes with the representation's data).
TEST(ServeAdminApi, OneTenantCarriesAStrongETagOfItsRecord) {
  Administering serving;
  const auto got = serving.ask_as(tenants_route + "/acme");
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  EXPECT_EQ(field(got, Field::cache_control), "no-store");
  const auto etag = std::string(field(got, Field::etag));
  ASSERT_GE(etag.size(), 3u);
  EXPECT_EQ(etag.front(), '"') << "strong: no W/";
  EXPECT_EQ(etag.back(), '"');
  const auto listed = object_of(serving.ask_as(tenants_route)).at("items").as_array().at(0).as_object();
  EXPECT_EQ(object_of(got), listed) << "the same tenant as the list gives";

  EXPECT_EQ(std::string(field(serving.ask_as(tenants_route + "/acme"), Field::etag)), etag) << "the same record, the same tag";
  const auto head = serving.ask_as(tenants_route + "/acme", reader, "HEAD");
  EXPECT_EQ(head.result_int(), 200u);
  EXPECT_EQ(std::string(field(head, Field::etag)), etag);

  serving.current = keyed({{"acme", 100}, {"other", 100}}, [](Tenant& tenant) { tenant.upload_max = 7; });
  EXPECT_NE(std::string(field(serving.ask_as(tenants_route + "/acme"), Field::etag)), etag) << "a changed record, a changed tag";
  serving.current = keyed({{"acme", 100}, {"other", 100}});
  EXPECT_EQ(std::string(field(serving.ask_as(tenants_route + "/acme"), Field::etag)), etag) << "the tag is the record's, not the load's";

  expect_error(serving.ask_as(tenants_route + "/nobody"), 404, "not_found", "a tenant not in force");
  expect_error(serving.ask_as(tenants_route + "/ACME"), 404, "not_found", "not a tenant's id");
}

// "Lists": sorted and filtered whole by the service, never a page at a time; the last tie broken by
// the id; a cursor carries its sort and filter; another field is 400 invalid.
TEST(ServeAdminApi, TheTenantsAreSortedFilteredAndPagedWhole) {
  Administering serving(keyed({{"a", 30}, {"b", 10}, {"c", 30}, {"d", 20}, {"e", 10}}, [](Tenant& tenant) {
    if (tenant.hosts.front() == "c.org") tenant.hosts = {"c.org", "www.example.net"};
  }));
  EXPECT_EQ(every_tenant(serving, "limit=2", 2), (std::vector<std::string>{"a", "b", "c", "d", "e"}));
  EXPECT_EQ(every_tenant(serving, "sort=-entries_max&limit=2", 2), (std::vector<std::string>{"a", "c", "d", "b", "e"}));
  EXPECT_EQ(every_tenant(serving, "sort=entries_max,-id&limit=1", 1), (std::vector<std::string>{"e", "b", "d", "c", "a"}));
  EXPECT_EQ(every_tenant(serving, "filter[entries_max][gte]=20&limit=2", 2), (std::vector<std::string>{"a", "c", "d"}));
  EXPECT_EQ(every_tenant(serving, "q=EXAMPLE", 100), (std::vector<std::string>{"c"})) << "a host is searched";
  EXPECT_EQ(every_tenant(serving, "filter[id]=e,a", 100), (std::vector<std::string>{"a", "e"}));

  const auto first = object_of(serving.ask_as(tenants_route + "?sort=-entries_max&limit=2"));
  const auto cursor = text_at(first, "next");
  expect_error(serving.ask_as(tenants_route + "?sort=entries_max&limit=2&cursor=" + cursor), 400, "invalid", "a cursor with another sort");
  expect_error(serving.ask_as(tenants_route + "?sort=hosts"), 400, "invalid", "an array is not sorted");
  expect_error(serving.ask_as(tenants_route + "?filter[upload_keys]=ci"), 400, "invalid", "nor filtered");
  expect_error(serving.ask_as(tenants_route + "?limit=0"), 400, "invalid", "a limit from 1");
}

// The contract's "Authentication" and "Errors": every route checks its scope; nothing is answered of
// a tenant before the tenants are loaded.
TEST(ServeAdminApi, TheTenantsNeedTheReadScopeAndWaitForTheirLoad) {
  Administering serving;
  for (const auto& target : {tenants_route, tenants_route + "/acme"}) {
    const auto unproved = serving.ask_as(target, "");
    expect_error(unproved, 401, "unauthorized", target);
    EXPECT_EQ(field(unproved, Field::www_authenticate), "Bearer realm=\"aonbharr\"");
    expect_error(serving.ask_as(target, nobody), 403, "forbidden", target);
    EXPECT_EQ(serving.ask_as(target, admin).result_int(), 200u) << target;
  }
  serving.current = nullptr;
  for (const auto& target : {tenants_route, tenants_route + "/acme"}) {
    const auto early = serving.ask_as(target);
    expect_error(early, 503, "busy", target);
    EXPECT_EQ(field(early, Field::retry_after), "1");
    // Why, so that an administrator knows which node to bring back; and only to one.
    EXPECT_EQ(text_at(object_of(early).at("error").as_object(), "message"), serving.not_loaded) << target;
    for (const auto& fields : {std::string(), nobody}) EXPECT_EQ(serving.ask_as(target, fields).body().find("node-3"), std::string::npos) << target;
  }
}

TEST(ServeAdminApi, ATenantIsAddedAndAnsweredWithItsTag) {
  Administering serving;
  const auto got = serving.send("POST", "/api/v1/tenants", settings_body("fresh"));
  ASSERT_EQ(got.result_int(), 201u) << got.body();
  EXPECT_EQ(field(got, Field::cache_control), "no-store");
  ASSERT_EQ(serving.intake.asked.size(), 1u);
  const auto& asked = serving.intake.asked.front();
  EXPECT_EQ(asked.kind, TenantWrite::Kind::add);
  EXPECT_EQ(asked.tenant, "fresh");
  EXPECT_EQ(asked.record, settings_record());
  const auto whole = object_of(got);
  EXPECT_EQ(text_at(whole, "id"), "fresh");
  EXPECT_EQ(text_at(whole, "durability"), "durable");
  EXPECT_EQ(text_at(whole, "cache"), "max-age=60");
  EXPECT_EQ(text_at(whole.at("headers").as_object(), "x-frame-options"), "DENY");
  EXPECT_TRUE(whole.at("upload_keys").as_array().empty());
  const auto tag = field(got, Field::etag);
  ASSERT_EQ(tag.size(), 66u) << tag;
  EXPECT_EQ(tag.front(), '"');
}

// openapi.json, `durability`; "Lists": a field whose values the document lists is sorted in the order listed.
TEST(ServeAdminApi, EveryLevelTheDocumentListsIsTakenAnsweredAndSortedAsListed) {
  const auto schemas = admin_document().at("components").at("schemas").as_object();
  std::vector<std::string> levels;
  for (const auto& level : schemas.at("Tenant").at("properties").at("durability").at("enum").as_array()) levels.emplace_back(level.as_string());
  ASSERT_EQ(levels, (std::vector<std::string>{"persisted", "replicated", "durable"}));
  for (const auto& level : levels) {
    SCOPED_TRACE(level);
    Administering serving;
    const auto got = serving.send("POST", "/api/v1/tenants", settings_body("fresh", level));
    ASSERT_EQ(got.result_int(), 201u) << got.body();
    EXPECT_EQ(text_at(object_of(got), "durability"), level);
    ASSERT_EQ(serving.intake.asked.size(), 1u);
    EXPECT_EQ(serving.intake.asked.front().record.durability, durability_named(level));
  }

  // By id they stand in another order than by level.
  Administering serving(keyed({{"a", 1}, {"b", 1}, {"c", 1}}, [](Tenant& tenant) {
    const auto& host = tenant.hosts.front();
    tenant.durability = host == "a.org" ? Durability::durable : host == "b.org" ? Durability::persisted : Durability::replicated;
  }));
  EXPECT_EQ(every_tenant(serving, "sort=durability&limit=1", 1), (std::vector<std::string>{"b", "c", "a"}));
  EXPECT_EQ(every_tenant(serving, "sort=-durability&limit=1", 1), (std::vector<std::string>{"a", "c", "b"}));
  EXPECT_EQ(every_tenant(serving, "filter[durability]=persisted", 100), (std::vector<std::string>{"b"}));
}

TEST(ServeAdminApi, AChangeIsOfTheRecordIfMatchNamesAndAnsweredWithItsTag) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  const auto read = serving.tag("acme");
  ASSERT_FALSE(read.empty());
  const auto held = serving.current->records.at("acme");
  const auto got = serving.send("PUT", "/api/v1/tenants/acme", settings_body(), admin + "If-Match: \"other\", " + read + "\r\n");
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  ASSERT_EQ(serving.intake.asked.size(), 1u);
  const auto& asked = serving.intake.asked.front();
  EXPECT_EQ(asked.kind, TenantWrite::Kind::change);
  EXPECT_EQ(asked.tenant, "acme");
  EXPECT_EQ(asked.record, settings_record());
  // The record the tag was taken from matches; any other does not.
  ASSERT_TRUE(asked.matches);
  EXPECT_TRUE(asked.matches(encode(held)));
  EXPECT_FALSE(asked.matches(encode(settings_record())));
  EXPECT_EQ(text_at(object_of(got), "id"), "acme");
  EXPECT_EQ(text_at(object_of(got), "index"), "home.html");
  EXPECT_NE(field(got, Field::etag), read);
  EXPECT_EQ(field(got, Field::etag).size(), 66u);

  // A weak tag never matches strongly (RFC 9110 13.1.1); `*` matches any record there is.
  serving.send("PUT", "/api/v1/tenants/acme", settings_body(), admin + "If-Match: W/" + read + "\r\n");
  ASSERT_EQ(serving.intake.asked.size(), 2u);
  EXPECT_FALSE(serving.intake.asked.back().matches(encode(held)));
  serving.send("PUT", "/api/v1/tenants/acme", settings_body(), admin + "If-Match: *\r\n");
  ASSERT_EQ(serving.intake.asked.size(), 3u);
  EXPECT_TRUE(serving.intake.asked.back().matches(encode(settings_record())));
}

// The contract's "Errors": `unavailable` says that nothing was made, `timed_out` that it may still be.
TEST(ServeAdminApi, EachOutcomeOfTheIntakeIsItsStatus) {
  using Outcome = TenantWritten::Outcome;
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  const auto if_match = admin + "If-Match: " + serving.tag("acme") + "\r\n";
  const std::vector<std::tuple<Outcome, unsigned, std::string>> cases{
      {Outcome::duplicate, 409u, "duplicate"}, {Outcome::absent, 404u, "not_found"}, {Outcome::changed, 412u, "changed"},
      {Outcome::refused, 400u, "invalid"},     {Outcome::busy, 503u, "busy"},        {Outcome::unavailable, 503u, "unavailable"},
      {Outcome::unknown, 503u, "timed_out"},
  };
  for (const auto& [outcome, status, code] : cases) {
    serving.intake.answer = [outcome = outcome](const TenantWrite&) { return TenantWritten{outcome, "because", {}}; };
    for (const bool post : {true, false}) {
      const auto got =
          post ? serving.send("POST", "/api/v1/tenants", settings_body("fresh")) : serving.send("PUT", "/api/v1/tenants/acme", settings_body(), if_match);
      const auto context = std::string(outcome_name(outcome)) + (post ? " POST" : " PUT");
      expect_error(got, status, code, context);
      EXPECT_EQ(field(got, Field::retry_after).empty(), status != 503u) << context;
      EXPECT_TRUE(field(got, Field::etag).empty()) << context;
    }
  }
}

// The write was made, so no 503: a client would take it as one to make again.
TEST(ServeAdminApi, AWriteMadeWhoseRecordCannotBeReadIsA500) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  serving.intake.answer = [](const TenantWrite&) { return TenantWritten{TenantWritten::Outcome::made, {}, bytes("garbage")}; };
  const auto if_match = admin + "If-Match: " + serving.tag("acme") + "\r\n";
  for (const bool post : {true, false}) {
    const auto got =
        post ? serving.send("POST", "/api/v1/tenants", settings_body("fresh")) : serving.send("PUT", "/api/v1/tenants/acme", settings_body(), if_match);
    expect_error(got, 500u, "internal", post ? "POST" : "PUT");
    EXPECT_TRUE(field(got, Field::retry_after).empty());
    EXPECT_TRUE(field(got, Field::etag).empty());
  }
}

TEST(ServeAdminApi, AChangeWithoutIfMatchIsRefusedAndAsksNothing) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  expect_error(serving.send("PUT", "/api/v1/tenants/acme", settings_body()), 428u, "if_match_required");
  EXPECT_TRUE(serving.intake.asked.empty());
}

TEST(ServeAdminApi, OnlyTheAdminScopeWrites) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  const auto if_match = "If-Match: " + serving.tag("acme") + "\r\n";
  for (const std::string& who : {reader, nobody}) {
    expect_error(serving.send("POST", "/api/v1/tenants", settings_body("fresh"), who), 403u, "forbidden", who);
    expect_error(serving.send("PUT", "/api/v1/tenants/acme", settings_body(), who + if_match), 403u, "forbidden", who);
  }
  for (const std::string& who : {std::string(), root_key}) {
    expect_error(serving.send("POST", "/api/v1/tenants", settings_body("fresh"), who), 401u, "unauthorized", who);
    expect_error(serving.send("PUT", "/api/v1/tenants/acme", settings_body(), who + if_match), 401u, "unauthorized", who);
  }
  EXPECT_TRUE(serving.intake.asked.empty());
}

TEST(ServeAdminApi, ABodyThatIsNotATenantIsRefusedAndAsksNothing) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  const auto if_match = admin + "If-Match: " + serving.tag("acme") + "\r\n";
  std::vector<std::string> bodies{
      "",
      "not json",
      "[]",
      settings_body().substr(1),
      settings_body("", "forever"),
      settings_body("", "replicated", "max-age=60, private"),
      "{\"extra\":1," + settings_body().substr(1),
      R"({"hosts":"a.example","durability":"replicated","entries_max":1,"upload_max":1,"cache":"","index":"","fallback":"","fallback_except":[],"headers":{}})",
      R"({"hosts":[],"durability":"replicated","entries_max":-1,"upload_max":1,"cache":"","index":"","fallback":"","fallback_except":[],"headers":{}})",
      R"({"hosts":[],"durability":"replicated","entries_max":1,"upload_max":1.5,"cache":"","index":"","fallback":"","fallback_except":[],"headers":{}})",
      R"({"hosts":[],"durability":"replicated","entries_max":1,"upload_max":1,"cache":"","index":"","fallback":"","fallback_except":[],"headers":{"x-a":1}})",
      R"({"hosts":[1],"durability":"replicated","entries_max":1,"upload_max":1,"cache":"","index":"","fallback":"","fallback_except":[],"headers":{}})",
  };
  for (const auto& name : {"hosts", "durability", "entries_max", "upload_max", "cache", "index", "fallback", "fallback_except", "headers"})
    bodies.push_back(without(name));
  for (const auto& body : bodies) {
    expect_error(serving.send("PUT", "/api/v1/tenants/acme", body, if_match), 400u, "invalid", body);
    // A NewTenant is the same with an id; a TenantSettings has none.
    const auto added = body.size() > 1 && body.front() == '{' ? "{\"id\":\"fresh\"," + body.substr(1) : body;
    expect_error(serving.send("POST", "/api/v1/tenants", added), 400u, "invalid", added);
  }
  expect_error(serving.send("PUT", "/api/v1/tenants/acme", settings_body("acme"), if_match), 400u, "invalid", "an id in TenantSettings");
  expect_error(serving.send("POST", "/api/v1/tenants", settings_body()), 400u, "invalid", "a NewTenant without its id");
  expect_error(serving.send("POST", "/api/v1/tenants", settings_body("Not-An-Id")), 400u, "invalid", "an id outside the grammar");
  EXPECT_TRUE(serving.intake.asked.empty());
}

TEST(ServeAdminApi, ABodyPastItsBoundIsRefusedAndAsksNothing) {
  AdminOptions bounded;
  bounded.body_bytes = 64;
  Administering serving(keyed({{"acme", 100}}), {}, bounded);
  ASSERT_SERVES(serving, "acme");
  const auto got = serving.send("POST", "/api/v1/tenants", settings_body("fresh"));
  expect_error(got, 413u, "invalid");
  EXPECT_TRUE(serving.intake.asked.empty());
}

// The contract's "Authentication": a verifier that cannot say is 503, never 401, which would sign a
// good caller out.
TEST(ServeAdminApi, AVerifierThatCannotSayIsA503) {
  Administering serving;
  serving.verifier.failing = true;
  expect_error(serving.ask_as(tenants_route), 503u, "unavailable");
  expect_error(serving.send("POST", tenants_route, settings_body("fresh")), 503u, "unavailable");
  EXPECT_TRUE(serving.intake.asked.empty());
}

// The contract's "Scopes": `<service>:admin` includes every other scope of that service.
TEST(ServeAdminApi, TheAdminScopeAloneReads) {
  Administering serving;
  ASSERT_SERVES(serving, "acme");
  for (const auto& target : {tenants_route, tenants_route + "/acme", acme}) EXPECT_EQ(serving.ask_as(target, admin_alone).result_int(), 200u) << target;
}

// The contract's "CORS": the console is on another origin, and only a listed one is answered.
TEST(ServeAdminApi, TheConsoleReadsAcrossOriginsAndNoOtherDoes) {
  Administering serving;
  const auto got = serving.ask_as(tenants_route + "/acme", reader + "Origin: " + console + "\r\n");
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  EXPECT_EQ(field(got, Field::access_control_allow_origin), console);
  EXPECT_NE(field(got, Field::access_control_expose_headers).find("ETag"), std::string::npos) << "a change needs the tag";
  EXPECT_EQ(field(got, Field::vary), "Origin");
  const auto refused = serving.ask_as(tenants_route, "Origin: " + console + "\r\n");
  expect_error(refused, 401u, "unauthorized");
  EXPECT_EQ(field(refused, Field::access_control_allow_origin), console) << "an error is read too";
  EXPECT_TRUE(field(serving.ask_as(tenants_route, reader + "Origin: https://other.example\r\n"), Field::access_control_allow_origin).empty());

  // A preflight carries no credential.
  const auto preflight = serving.ask_as(tenants_route + "/acme",
                                        "Origin: " + console +
                                            "\r\nAccess-Control-Request-Method: PUT\r\n"
                                            "Access-Control-Request-Headers: authorization,content-type,if-match\r\n",
                                        "OPTIONS");
  EXPECT_EQ(preflight.result_int() / 100, 2u) << preflight.body();
  EXPECT_EQ(field(preflight, Field::access_control_allow_origin), console);
  EXPECT_NE(field(preflight, Field::access_control_allow_methods).find("PUT"), std::string::npos);
}

// A write may wait for its members longer than a read may take: the route waits as long as it is told,
// then says that the write may still be made.
TEST(ServeAdminApi, AWriteIsWaitedForAsLongAsItsRouteSays) {
  AdminOptions patient;
  patient.write_wait = std::chrono::seconds(90);
  Administering serving(keyed({{"acme", 100}}), {}, patient);
  serving.intake.holding = true;
  const auto text = "POST " + tenants_route + " HTTP/1.1\r\nHost: node.example\r\n" + admin +
                    "Content-Type: application/json\r\nContent-Length: " + std::to_string(settings_body("fresh").size()) + "\r\n\r\n" + settings_body("fresh");
  const auto first = serving.connect();
  auto reading = serving.begin(first, text);
  ASSERT_TRUE(serving.cluster.until([&] { return serving.intake.held.size() == 1; }));
  serving.cluster.time.advance(std::chrono::seconds(60));
  serving.intake.release();
  auto got = serving.finish(reading);
  ASSERT_TRUE(got);
  EXPECT_EQ(got->result_int(), 201u) << got->body();

  const auto second = serving.connect();
  reading = serving.begin(second, text);
  ASSERT_TRUE(serving.cluster.until([&] { return serving.intake.held.size() == 1; }));
  // To the route's deadline and no further: the core closes the connection a second later.
  serving.cluster.time.advance(patient.write_wait);
  got = serving.finish(reading);
  ASSERT_TRUE(got);
  expect_error(*got, 503u, "timed_out");
  serving.intake.release();
}
