//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The tenants' admin API over an HTTP connection held in memory: TODO/2026-12-26-cluster-conformance.md,
// "Tenants" (the API on merged fields and decided claims), and Tir Admin's contract
// (../tir-admin/docs/admin-api.md, "Changes"): a node alone makes, changes and ends tenants; a write short of
// its spread is a success that says so in Tir-Spread and `spread`, never 204; each claim is said where it
// stands and undoes nothing; a tag in If-Match is refused on a merged object, and
// If-Held guards a change by what this node holds. And aonbharr/admin/openapi.json, which says each answer.
// RFC 9110 13.1.1 (If-Match), 8.8.3 (a strong tag), 9.1 (HEAD wherever GET is), 10.2.3 (Retry-After).

#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant_claims.h"
#include "aonbharr/names/tenant_writes.h"
#include "aonbharr/serve/admin_api.h"
#include "aonbharr/serve/tenant_api.h"
#include "aonbharr/test/fixtures/admin_kit.h"
#include "aonbharr/test/fixtures/described.h"
#include "aonbharr/test/fixtures/fake_claim_keys.h"
#include "aonbharr/test/fixtures/fake_tenant_space.h"
#include "aonbharr/test/fixtures/keys.h"
#include "aonbharr/test/fixtures/serving.h"
#include "aonbharr/version.h"
#include "dannan/admin/api.h"
#include "dannan/test/fixtures/stepped_time.h"

namespace aonbharr::serve::test {
namespace {

using dannan::status::LogLevel;
using names::identity_text;
using names::NamedTenant;
using names::TenantIdentity;
using names::tenants_of;

const std::string first_id = "01000000000000000000000000000000";
const std::string second_id = "02000000000000000000000000000000";

std::string body_of(const std::string& name, const std::string& hosts = R"("a.org")", const std::string& index = "") {
  return R"({"name":")" + name + R"(","hosts":[)" + hosts + R"(],"durability":"replicated","entries_max":10,"upload_max":100,"cache":"","index":")" + index +
         R"(","fallback":"","fallback_except":[],"headers":{}})";
}

std::string at(const std::string& id) { return tenants_route + "/" + id; }

// Where the claims of the tenant an answer describes stand.
std::string name_stands(const Answer& got) {
  const auto whole = object_of(got);
  return whole.contains("claims") ? text_at(whole.at("claims").as_object(), "name") : "";
}
std::string host_stands(const Answer& got, const std::string& host) {
  const auto whole = object_of(got);
  return whole.contains("claims") ? text_at(whole.at("claims").at("hosts").as_object(), host) : "";
}

class OfTenants : public HttpServing {
 public:
  explicit OfTenants(TenantApiOptions options = {})
      : HttpServing(keyed({{"acme", 100}}), 1), claiming(space, keys), writes(space, claiming, cluster.world.io.get_executor()) {
    api = std::make_unique<TenantApi>(
        writes, claiming, [this] { return TenantIdentity{++drawn}; }, options, dannan::status::ScopedLogger(log, "aonbharr.tenants"));
    dannan::admin::ApiOptions common;
    common.service = "aonbharr";
    common.version = aonbharr::version;
    kit =
        std::make_unique<dannan::admin::Api>(common, verifier, cluster.time, wall, cluster.world.io.get_executor(), dannan::status::ScopedLogger(log, "admin"));
    api->add_routes(*kit);
    dannan::http::Router router;
    kit->install(router);
    start(std::move(router), kit->error_body());
  }
  ~OfTenants() {
    shut();
    api->stop();
  }

  Answer send(const std::string& method, const std::string& target, const std::string& body = {}, const std::string& fields = admin) {
    const std::string content = body.empty() ? "\r\n" : "Content-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    const auto got = exchange(connect(), method + " " + target + " HTTP/1.1\r\nHost: node.example\r\n" + fields + content);
    EXPECT_TRUE(got) << method << " " << target;
    return got.value_or(Answer{});
  }
  Answer read(const std::string& target) { return send("GET", target, {}, reader); }
  void make(const std::string& name, const std::string& hosts = R"("a.org")") {
    const auto got = send("POST", tenants_route, body_of(name, hosts));
    ASSERT_EQ(got.result_int(), 201u) << got.body();
  }
  std::vector<std::string> ids(const std::string& query) {
    const auto got = read(tenants_route + query);
    EXPECT_EQ(got.result_int(), 200u) << got.body();
    std::vector<std::string> out;
    if (got.result_int() == 200u)
      for (const auto& item : object_of(got).at("items").as_array()) out.push_back(text_at(item.as_object(), "id"));
    return out;
  }
  std::optional<NamedTenant> standing(const TenantIdentity& identity) {
    const auto here = tenants_of(space.entries);
    const auto found = here.tenants.find(identity);
    return found == here.tenants.end() ? std::nullopt : std::optional(found->second);
  }

  uint8_t drawn = 0;
  fixtures::FakeTenantSpace space;
  fixtures::FakeClaimKeys keys;
  names::TenantClaiming claiming;
  names::TenantWrites writes;
  GrantingVerifier verifier;
  dannan::test::SteppedWall wall;
  std::unique_ptr<dannan::admin::Api> kit;
  std::unique_ptr<TenantApi> api;
};

TEST(ServeTenantApi, ATenantIsMadeUnderTheIdentityDrawnAndReadBackAlike) {
  OfTenants here;
  const auto made = here.send("POST", tenants_route, body_of("acme", R"("a.org","*.b.org")"));
  ASSERT_EQ(made.result_int(), 201u) << made.body();
  const auto whole = object_of(made);
  EXPECT_EQ(text_at(whole, "id"), first_id);
  EXPECT_EQ(text_at(whole, "name"), "acme");
  EXPECT_EQ(text_at(whole, "durability"), "replicated");
  EXPECT_EQ(name_stands(made), "confirmed");
  EXPECT_EQ(host_stands(made, "a.org"), "confirmed");
  EXPECT_EQ(host_stands(made, "*.b.org"), "confirmed");
  EXPECT_FALSE(whole.contains("spread"));
  EXPECT_EQ(made["Tir-Spread"], "");

  const auto got = here.read(at(first_id));
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  EXPECT_EQ(object_of(got), whole);
  EXPECT_EQ(field(got, Field::etag), field(made, Field::etag));
  EXPECT_TRUE(field(got, Field::etag).starts_with("\""));
  EXPECT_EQ(here.send("HEAD", at(first_id), {}, reader).result_int(), 200u);
}

TEST(ServeTenantApi, ANodeAloneMakesChangesAndEndsATenantAndSaysHowFarItSpread) {
  OfTenants here;
  here.space.held = 1;
  here.space.unseen = {"node-b", "node-c"};
  here.keys.cut_off = true;
  const auto expect_short = [&](const Answer& got, unsigned status) {
    EXPECT_EQ(got.result_int(), status) << got.body();
    EXPECT_EQ(got["Tir-Spread"], "held=1, sought=3");
    const auto whole = object_of(got);
    ASSERT_TRUE(whole.contains("spread")) << got.body();
    EXPECT_EQ(whole.at("spread").at("held").to_number<int>(), 1);
    EXPECT_EQ(whole.at("spread").at("sought").to_number<int>(), 3);
  };
  const auto made = here.send("POST", tenants_route, body_of("acme"));
  expect_short(made, 201);
  EXPECT_EQ(name_stands(made), "waiting");
  EXPECT_EQ(host_stands(made, "a.org"), "waiting");
  EXPECT_EQ(here.log->count(LogLevel::warn, "node-b, node-c"), 1u);

  expect_short(here.send("PUT", at(first_id), body_of("acme", R"("a.org")", "home.html")), 200);
  EXPECT_EQ(here.standing({1})->record.index, "home.html");

  const auto ended = here.send("DELETE", at(first_id));
  expect_short(ended, 200);
  EXPECT_EQ(object_of(ended).size(), 1u) << "there is no resource left to describe";
  EXPECT_EQ(here.standing({1}), std::nullopt);
}

TEST(ServeTenantApi, AnEndThatReachedItsSpreadHasNoContentAndIsForGood) {
  OfTenants here;
  here.make("acme");
  const auto ended = here.send("DELETE", at(first_id));
  EXPECT_EQ(ended.result_int(), 204u);
  EXPECT_EQ(ended.body(), "");
  EXPECT_FALSE(here.keys.held.contains("host/a.org"));
  expect_error(here.read(at(first_id)), 404, "not_found");
  expect_error(here.send("PUT", at(first_id), body_of("acme")), 404, "not_found");
  expect_error(here.send("DELETE", at(first_id)), 404, "not_found");
  EXPECT_EQ(here.ids(""), std::vector<std::string>{});
}

TEST(ServeTenantApi, AClaimAnotherTenantHasIsSaidByAWriteAndByAReadingThatDecidesNothing) {
  OfTenants here;
  here.make("acme", R"("shared.org")");
  const auto made = here.send("POST", tenants_route, body_of("bolt", R"("b.org","shared.org")"));
  ASSERT_EQ(made.result_int(), 201u) << made.body();
  EXPECT_EQ(host_stands(made, "shared.org"), "taken by another");
  EXPECT_EQ(host_stands(made, "b.org"), "confirmed");
  const auto asked = here.keys.asked.size();
  const auto got = here.read(at(second_id));
  EXPECT_EQ(object_of(got), object_of(made));
  const auto listed = object_of(here.read(tenants_route + "?filter[name]=bolt"));
  EXPECT_EQ(listed.at("items").as_array().at(0).as_object(), object_of(made));
  EXPECT_EQ(here.keys.asked.size(), asked);
}

TEST(ServeTenantApi, ANameATenantHereHasIsADuplicate) {
  OfTenants here;
  here.make("acme");
  expect_error(here.send("POST", tenants_route, body_of("acme", R"("b.org")")), 409, "duplicate");
  EXPECT_EQ(here.space.writes.size(), 1u);
}

TEST(ServeTenantApi, AChangeRenamesKeepsTheUploadKeysAndMovesTheTag) {
  OfTenants here;
  here.make("acme");
  auto keyed_tenant = *here.standing({1});
  keyed_tenant.record.upload_keys = {key_of("acme", "ci", 1, "/builds")};
  for (const auto& [key, value] : names::change_tenant({1}, here.space.entries, keyed_tenant)) here.space.entries.insert_or_assign(key, value);
  const auto before = field(here.read(at(first_id)), Field::etag);

  const auto renamed = here.send("PUT", at(first_id), body_of("bolt"), admin + "If-Match: *\r\n");
  ASSERT_EQ(renamed.result_int(), 200u) << renamed.body();
  EXPECT_EQ(text_at(object_of(renamed), "id"), first_id);
  EXPECT_EQ(text_at(object_of(renamed), "name"), "bolt");
  EXPECT_NE(field(renamed, Field::etag), before);
  EXPECT_EQ(here.standing({1})->record.upload_keys, keyed_tenant.record.upload_keys);
  const auto keys = object_of(renamed).at("upload_keys").as_array();
  ASSERT_EQ(keys.size(), 1u);
  EXPECT_EQ(keys.at(0).as_object(), (json::object{{"id", "ci"}, {"scope", "/builds"}})) << "never the verifier";
}

TEST(ServeTenantApi, ATagInIfMatchIsRefusedNamingWhatGuardsAMergedObject) {
  OfTenants here;
  here.make("acme");
  const auto guarded = admin + "If-Match: " + field(here.read(at(first_id)), Field::etag) + "\r\n";
  for (const auto& got : {here.send("PUT", at(first_id), body_of("bolt"), guarded), here.send("DELETE", at(first_id), {}, guarded)}) {
    expect_error(got, 400, "invalid");
    EXPECT_NE(got.body().find("If-Held"), std::string::npos) << got.body();
  }
  expect_error(here.send("DELETE", at(first_id), {}, admin + "If-Match: acme\r\n"), 400, "invalid");
  EXPECT_EQ(here.space.writes.size(), 1u);
}

// "Changes": the guard says "this node held what you saw", so a node cut off judges it by its own copy.
TEST(ServeTenantApi, AChangeOrAnEndGuardedByIfHeldIsMadeOnlyOfWhatWasRead) {
  OfTenants here;
  here.make("acme");
  here.space.held = 1;
  here.keys.cut_off = true;
  const auto guarded = [&](const std::string& tag) { return admin + "If-Held: " + tag + "\r\n"; };
  const auto read = field(here.read(at(first_id)), Field::etag);
  const auto changed = here.send("PUT", at(first_id), body_of("bolt"), guarded(read));
  ASSERT_EQ(changed.result_int(), 200u) << changed.body();
  const auto now = field(changed, Field::etag);
  EXPECT_NE(now, read);

  expect_error(here.send("PUT", at(first_id), body_of("carp"), guarded(read)), 412, "aonbharr.not_held");
  expect_error(here.send("DELETE", at(first_id), {}, guarded(read)), 412, "aonbharr.not_held");
  EXPECT_EQ(here.space.writes.size(), 2u);
  EXPECT_EQ(here.standing({1})->name, "bolt");
  EXPECT_EQ(here.send("DELETE", at(first_id), {}, guarded(now)).result_int(), 200u) << "short of its spread, and made";
  EXPECT_EQ(here.standing({1}), std::nullopt);
}

TEST(ServeTenantApi, NoTagIsHeldOfATenantThatCannotBeReadWhole) {
  OfTenants here;
  here.make("acme");
  const auto read = field(here.read(at(first_id)), Field::etag);
  here.space.entries[first_id + "/upload_key/" + std::string(64, 'a')] = {names::tenant_field_format + 1};
  expect_error(here.send("DELETE", at(first_id), {}, admin + "If-Held: " + read + "\r\n"), 412, "aonbharr.not_held");
  EXPECT_EQ(here.space.writes.size(), 1u);
  EXPECT_EQ(here.send("DELETE", at(first_id)).result_int(), 204u);
}

TEST(ServeTenantApi, OneThatCannotBeReadWholeIsSaidToBeAndCanBeEnded) {
  OfTenants here;
  here.make("acme");
  here.make("bolt", R"("b.org")");
  // An upload key's entry of a format not known here, and a change whose tenant has not come yet.
  const std::string verifier(64, 'a');
  here.space.entries[first_id + "/upload_key/" + verifier] = {names::tenant_field_format + 1};
  const std::string third_id = "03000000000000000000000000000000";
  auto changed = *here.standing({2});
  changed.record.index = "home.html";
  for (const auto& [key, value] : names::change_tenant({2}, here.space.entries, changed)) here.space.entries[third_id + key.substr(third_id.size())] = value;

  EXPECT_EQ(here.ids("?sort=name"), (std::vector<std::string>{second_id, first_id, third_id})) << "none is left out, and a tenant with no name is last";
  EXPECT_EQ(here.ids("?q=cannot%20be%20read"), std::vector<std::string>{first_id});
  const auto got = here.read(at(first_id));
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  EXPECT_EQ(object_of(got).size(), 2u) << got.body();
  EXPECT_FALSE(text_at(object_of(got), "unreadable").empty());
  EXPECT_EQ(got.body().find(verifier), std::string::npos);
  EXPECT_EQ(field(got, Field::etag), "");
  expect_error(here.send("PUT", at(first_id), body_of("acme")), 400, "invalid");
  EXPECT_EQ(here.log->text().find(verifier), std::string::npos);
  EXPECT_EQ(here.send("DELETE", at(first_id)).result_int(), 204u);
  EXPECT_EQ(here.ids("?sort=name"), (std::vector<std::string>{second_id, third_id}));
}

TEST(ServeTenantApi, TheListIsSortedAndFilteredByNameAndPaged) {
  OfTenants here;
  here.make("zeta", R"("z.org")");
  here.make("acme");
  EXPECT_EQ(here.ids(""), (std::vector<std::string>{first_id, second_id}));
  EXPECT_EQ(here.ids("?sort=name"), (std::vector<std::string>{second_id, first_id}));
  EXPECT_EQ(here.ids("?filter[name]=zeta"), std::vector<std::string>{first_id});
  EXPECT_EQ(here.ids("?q=ACME"), std::vector<std::string>{second_id});
  const auto page = object_of(here.read(tenants_route + "?sort=name&limit=1"));
  EXPECT_EQ(here.ids("?sort=name&limit=1&cursor=" + text_at(page, "next")), std::vector<std::string>{first_id});
  expect_error(here.read(tenants_route + "?sort=claims"), 400, "invalid");
}

TEST(ServeTenantApi, WhatCannotBeReadOrIsNotKnownMadeIsAskedAgain) {
  OfTenants here;
  here.make("acme");
  const auto expect_again = [](const Answer& got, const std::string& code) {
    expect_error(got, 503, code);
    EXPECT_FALSE(field(got, Field::retry_after).empty());
  };
  here.space.lose_writes = true;
  expect_again(here.send("PUT", at(first_id), body_of("bolt")), "timed_out");
  here.space.lose_writes = false;
  here.space.unreadable = true;
  expect_again(here.read(tenants_route), "busy");
  expect_again(here.read(at(first_id)), "busy");
  expect_again(here.send("PUT", at(first_id), body_of("bolt")), "busy");
  here.space.unreadable = false;
  // The claims alone unread: the tenant is shown, and none of them is called had.
  here.keys.unreadable = true;
  EXPECT_EQ(name_stands(here.read(at(first_id))), "waiting");
  here.keys.unreadable = false;
  here.api->stop();
  expect_again(here.read(tenants_route), "busy");
  expect_again(here.send("POST", tenants_route, body_of("bolt")), "busy");
  expect_again(here.send("DELETE", at(first_id)), "busy");
}

TEST(ServeTenantApi, ASecondWriteOfATenantInHandIsBusy) {
  OfTenants here;
  here.make("acme");
  here.space.hold_writes = true;
  const auto body = body_of("bolt");
  const auto first = here.begin(here.connect(), "PUT " + at(first_id) + " HTTP/1.1\r\nHost: node.example\r\n" + admin +
                                                    "Content-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
  ASSERT_TRUE(here.cluster.until([&] { return here.space.writes.size() == 2; }));
  expect_error(here.send("PUT", at(first_id), body_of("carp")), 503, "busy");
  here.space.release();
  const auto made = here.finish(first);
  ASSERT_TRUE(made);
  EXPECT_EQ(made->result_int(), 200u) << made->body();
  EXPECT_EQ(here.standing({1})->name, "bolt");
}

TEST(ServeTenantApi, ABodyThatIsNoTenantAsksNothing) {
  OfTenants here;
  const auto good = body_of("acme");
  const auto with = [&](const std::string& from, const std::string& to) {
    auto out = good;
    return out.replace(out.find(from), from.size(), to);
  };
  for (const auto& body : {with(R"("name":"acme",)", ""), with(R"("name":"acme")", R"("name":"-Acme")"), with(R"("name":"acme")", R"("name":7)"),
                           with(R"("name":"acme")", R"("id":"acme","name":"acme")"), with("replicated", "somewhere"), with("a.org", "a b")})
    expect_error(here.send("POST", tenants_route, body), 400, "invalid", body);
  EXPECT_TRUE(here.space.writes.empty());
  for (const auto id : {"acme", "0100000000000000000000000000000", "0A000000000000000000000000000000"}) expect_error(here.read(at(id)), 404, "not_found", id);
}

TEST(ServeTenantApi, AReaderReadsAndOnlyAnAdministratorWrites) {
  OfTenants here;
  here.make("acme");
  EXPECT_EQ(here.read(tenants_route).result_int(), 200u);
  expect_error(here.send("POST", tenants_route, body_of("bolt"), reader), 403, "forbidden");
  expect_error(here.send("PUT", at(first_id), body_of("bolt"), reader), 403, "forbidden");
  expect_error(here.send("DELETE", at(first_id), {}, reader), 403, "forbidden");
  expect_error(here.send("GET", tenants_route, {}, nobody), 403, "forbidden");
  expect_error(here.send("GET", tenants_route, {}, ""), 401, "unauthorized");
  EXPECT_EQ(here.space.writes.size(), 1u);
}

// A program is written from the document alone, so each shape a tenant's answers take is one it says.
TEST(ServeTenantApi, TheDocumentDescribesEveryAnswer) {
  OfTenants here;
  const auto document = admin_document();
  const std::string all = "/tenants";
  const std::string one = "/tenants/{tenant}";
  const auto expect = [&](const std::string& path, const std::string& method, unsigned status, const Answer& got) {
    EXPECT_EQ(got.result_int(), status) << method << " " << path << " " << got.body();
    expect_described(document, path, method, got);
  };
  expect(all, "get", 200, here.read(tenants_route));
  expect(all, "post", 201, here.send("POST", tenants_route, body_of("acme", R"("a.org","shared.org")")));
  expect(all, "post", 409, here.send("POST", tenants_route, body_of("acme")));
  here.keys.cut_off = true;
  here.space.held = 1;
  expect(all, "post", 201, here.send("POST", tenants_route, body_of("bolt", R"("shared.org")")));
  expect(one, "put", 200, here.send("PUT", at(first_id), body_of("acme", R"("a.org")", "home.html")));
  expect(one, "get", 200, here.read(at(first_id)));
  here.space.entries[first_id + "/upload_key/" + std::string(64, 'a')] = {names::tenant_field_format + 1};
  expect(one, "get", 200, here.read(at(first_id)));
  expect(all, "get", 200, here.read(tenants_route));
  expect(all, "get", 200, here.read(tenants_route + "?limit=1"));
  expect(one, "delete", 412, here.send("DELETE", at(first_id), {}, admin + "If-Held: \"other\"\r\n"));
  expect(one, "delete", 200, here.send("DELETE", at(first_id)));
  here.keys.cut_off = false;
  here.space.held = 3;
  expect(one, "delete", 204, here.send("DELETE", at(second_id)));
  expect(one, "get", 404, here.read(at(second_id)));
}

}  // namespace
}  // namespace aonbharr::serve::test
