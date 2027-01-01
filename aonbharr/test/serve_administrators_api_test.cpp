//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The administrators' admin API over an HTTP connection held in memory: TODO/2027-01-01-administrators-route.md
// (the routes, what a write says, the tests), the conformance note's "Administrators", Tom's ruling that
// "removing an administrator is FINAL. A removal marker beats any later edit, and is kept for good", and Tir
// Admin's contract (../tir-admin/docs/admin-api.md, "Changes"): a write short of its spread is a success that
// says so, never 204; If-Match is refused on a merged object; a read of a copy that is not whole is 503.
// The contract's error table, which has no 410 or 501: a withdrawn record is 404 to GET and 409 to PUT. RFC 9110 13.1.1 (If-Match), 9.1 (HEAD wherever GET
// is), 10.2.2 (Location).

#include <gtest/gtest.h>

#include <boost/json/serialize.hpp>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "aonbharr/node/administrators.h"
#include "aonbharr/serve/admin_api.h"
#include "aonbharr/serve/administrators_api.h"
#include "aonbharr/test/fixtures/admin_kit.h"
#include "aonbharr/test/fixtures/fake_administrators_space.h"
#include "aonbharr/test/fixtures/keys.h"
#include "aonbharr/test/fixtures/serving.h"
#include "aonbharr/version.h"
#include "dannan/admin/api.h"
#include "dannan/test/fixtures/stepped_time.h"

namespace aonbharr::serve::test {
namespace {

using dannan::status::LogLevel;

const std::string first_key(64, 'a');
const std::string second_key(64, 'b');
const std::string third_key(64, 'c');
const std::string first_issuer = "01000000000000000000000000000000";
const std::string second_issuer = "02000000000000000000000000000000";
const std::string root_pem = "-----BEGIN CERTIFICATE-----\nAA==\n-----END CERTIFICATE-----\n";

std::string token_body(const std::string& subject, const std::string& scopes = R"("aonbharr:admin")", const std::string& name = "CI") {
  return R"({"subject":")" + subject + R"(","name":")" + name + R"(","scopes":[)" + scopes + "]}";
}
std::string issuer_body(const std::string& url, const std::string& root = root_pem) {
  json::object body{{"url", url}, {"root", root}};
  return boost::json::serialize(body);
}
std::string token_at(const std::string& key) { return administrators_route + "/" + key; }
std::string issuer_at(const std::string& id) { return issuers_route + "/" + id; }

dannan::net::Bytes digest_of(char hex) { return dannan::net::Bytes(32, static_cast<uint8_t>(hex == 'a' ? 0xaa : hex == 'b' ? 0xbb : 0xcc)); }
std::string stored_token(char hex) { return node::token_key(digest_of(hex)); }

class OfAdministrators : public HttpServing {
 public:
  explicit OfAdministrators(AdministratorsApiOptions options = {}) : HttpServing(keyed({{"acme", 100}}), 1) {
    api = std::make_unique<AdministratorsApi>(
        space, [this] { return lacking; }, [this] { return node::IssuerIdentity{++drawn}; }, options,
        dannan::status::ScopedLogger(log, "aonbharr.administrators"));
    dannan::admin::ApiOptions common;
    common.service = "aonbharr";
    common.version = aonbharr::version;
    common.schemas = admin_schemas();
    kit =
        std::make_unique<dannan::admin::Api>(common, verifier, cluster.time, wall, cluster.world.io.get_executor(), dannan::status::ScopedLogger(log, "admin"));
    api->add_routes(*kit);
    dannan::http::Router router;
    kit->install(router);
    start(std::move(router), kit->error_body());
  }
  ~OfAdministrators() {
    shut();
    api->stop();
  }

  Answer send(const std::string& method, const std::string& target, const std::string& body = {}, const std::string& fields = admin) {
    const std::string content = body.empty() ? "\r\n" : "Content-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    const auto got = exchange(connect(), method + " " + target + " HTTP/1.1\r\nHost: node.example\r\n" + fields + content);
    EXPECT_TRUE(got) << method << " " << target;
    return got.value_or(Answer{});
  }
  Answer read(const std::string& target) { return send("GET", target); }
  void make(const std::string& key, const std::string& body = token_body("ci")) {
    const auto got = send("PUT", token_at(key), body);
    ASSERT_EQ(got.result_int(), 201u) << got.body();
  }
  std::string trust(const std::string& url) {
    const auto got = send("POST", issuers_route, issuer_body(url));
    EXPECT_EQ(got.result_int(), 201u) << got.body();
    return got.result_int() == 201u ? text_at(object_of(got), "id") : "";
  }
  // The items of a list, each its key or id.
  std::vector<std::string> listed(const std::string& target, const std::string& key = "key") {
    const auto got = read(target);
    EXPECT_EQ(got.result_int(), 200u) << got.body();
    std::vector<std::string> out;
    if (got.result_int() != 200u) return out;
    const auto whole = object_of(got);
    for (const auto& item : whole.at("items").as_array()) out.push_back(text_at(item.as_object(), key));
    return out;
  }
  std::size_t markers() const {
    std::size_t out = 0;
    for (const auto& [key, value] : space.entries) out += key.starts_with("withdrawn/");
    return out;
  }

  uint8_t drawn = 0;
  std::optional<std::string> lacking;
  fixtures::FakeAdministratorsSpace space;
  GrantingVerifier verifier;
  dannan::test::SteppedWall wall;
  std::unique_ptr<dannan::admin::Api> kit;
  std::unique_ptr<AdministratorsApi> api;
};

void expect_remaining(const Answer& got, bool admin_tokens, bool issuers) {
  const auto whole = object_of(got);
  ASSERT_TRUE(whole.contains("remaining")) << got.body();
  const auto& remaining = whole.at("remaining").as_object();
  EXPECT_EQ(remaining.at("admin_tokens").as_bool(), admin_tokens) << got.body();
  EXPECT_EQ(remaining.at("issuers").as_bool(), issuers) << got.body();
}

TEST(ServeAdministratorsApi, ATokenIsMadeByItsHashThenChangedAndReadBackAlike) {
  OfAdministrators here;
  const auto made = here.send("PUT", token_at(first_key), token_body("ci", R"("aonbharr:read")"));
  ASSERT_EQ(made.result_int(), 201u) << made.body();
  const auto whole = object_of(made);
  EXPECT_EQ(text_at(whole, "key"), first_key);
  EXPECT_EQ(text_at(whole, "subject"), "ci");
  EXPECT_EQ(text_at(whole, "name"), "CI");
  EXPECT_EQ(whole.at("scopes").as_array(), (json::array{"aonbharr:read"}));
  EXPECT_FALSE(whole.contains("spread"));
  EXPECT_EQ(made["Tir-Spread"], "");
  const auto stored = here.space.entries.find(stored_token('a'));
  ASSERT_NE(stored, here.space.entries.end());
  EXPECT_EQ(node::decode_token(digest_of('a'), stored->second).subject, "ci");

  const auto got = here.read(token_at(first_key));
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  EXPECT_EQ(object_of(got), whole);
  EXPECT_EQ(here.send("HEAD", token_at(first_key)).result_int(), 200u);

  const auto changed = here.send("PUT", token_at(first_key), token_body("ci", R"("aonbharr:read","aonbharr:admin")"));
  ASSERT_EQ(changed.result_int(), 200u) << changed.body();
  EXPECT_EQ(object_of(changed).at("scopes").as_array(), (json::array{"aonbharr:read", "aonbharr:admin"}));
  EXPECT_FALSE(object_of(changed).contains("remaining")) << "nothing was taken away";
  EXPECT_EQ(here.space.writes.size(), 2u);
  EXPECT_EQ(here.listed(administrators_route), std::vector<std::string>{first_key});
  EXPECT_EQ(here.log->count(LogLevel::info, "ci"), 2u) << "each write is logged with the caller's subject";
}

TEST(ServeAdministratorsApi, AWriteShortOfItsSpreadSaysHowFarItSpread) {
  OfAdministrators here;
  here.space.held = 1;
  here.space.unseen = {"node-b", "node-c"};
  const auto expect_short = [](const Answer& got, unsigned status) {
    EXPECT_EQ(got.result_int(), status) << got.body();
    EXPECT_EQ(got["Tir-Spread"], "held=1, sought=3");
    const auto whole = object_of(got);
    ASSERT_TRUE(whole.contains("spread")) << got.body();
    EXPECT_EQ(whole.at("spread").at("held").to_number<int>(), 1);
    EXPECT_EQ(whole.at("spread").at("sought").to_number<int>(), 3);
  };
  expect_short(here.send("PUT", token_at(first_key), token_body("ci")), 201);
  EXPECT_EQ(here.log->count(LogLevel::warn, "node-b, node-c"), 1u);
  expect_short(here.send("PUT", token_at(first_key), token_body("ci", R"("aonbharr:read")")), 200);
  expect_short(here.send("DELETE", token_at(first_key)), 200);
  const auto id = here.send("POST", issuers_route, issuer_body("https://id.example"));
  expect_short(id, 201);
  expect_short(here.send("DELETE", issuer_at(first_issuer)), 200);
}

TEST(ServeAdministratorsApi, AWithdrawalIsFinalAndSentTwiceWritesOneMarker) {
  OfAdministrators here;
  here.make(first_key);
  const auto ended = here.send("DELETE", token_at(first_key));
  ASSERT_EQ(ended.result_int(), 200u) << ended.body();
  EXPECT_NE(ended.result_int(), 204u);
  EXPECT_EQ(here.markers(), 1u);
  const auto again = here.send("DELETE", token_at(first_key));
  EXPECT_EQ(again.result_int(), 200u) << again.body();
  EXPECT_EQ(here.space.writes.size(), 2u) << "the second withdrawal writes nothing";

  expect_error(here.read(token_at(first_key)), 404, "aonbharr.withdrawn");
  expect_error(here.send("PUT", token_at(first_key), token_body("ci")), 409, "aonbharr.withdrawn");
  EXPECT_EQ(here.space.writes.size(), 2u);
  EXPECT_EQ(here.listed(administrators_route), std::vector<std::string>{});
  expect_error(here.read(token_at(second_key)), 404, "not_found");
}

TEST(ServeAdministratorsApi, AWithdrawalWinsOverAChangeMadeLaterElsewhereAndOverOneBroughtAfter) {
  OfAdministrators here;
  here.make(first_key);
  ASSERT_EQ(here.send("DELETE", token_at(first_key)).result_int(), 200u);
  // Another node, cut off, changed the record after the withdrawal; the change arrives here.
  dannan::admin::Token later{"ci", std::string("CI"), digest_of('a'), {std::string(admin_scope)}};
  here.space.entries[stored_token('a')] = node::encode(later);
  expect_error(here.read(token_at(first_key)), 404, "aonbharr.withdrawn");
  EXPECT_EQ(here.listed(administrators_route), std::vector<std::string>{});

  // Withdrawn here before its record came: the record, brought after, grants nothing.
  ASSERT_EQ(here.send("DELETE", token_at(second_key)).result_int(), 200u);
  later.digest = digest_of('b');
  here.space.entries[stored_token('b')] = node::encode(later);
  expect_error(here.read(token_at(second_key)), 404, "aonbharr.withdrawn");
  EXPECT_EQ(here.listed(administrators_route), std::vector<std::string>{});
}

TEST(ServeAdministratorsApi, TheLastAdministratorIsWithdrawnLikeAnyOtherAndTheAnswerSaysWhatIsLeft) {
  OfAdministrators here;
  here.make(first_key);
  here.make(second_key, token_body("reader", R"("aonbharr:read")"));
  const auto ended = here.send("DELETE", token_at(first_key));
  ASSERT_EQ(ended.result_int(), 200u) << ended.body();
  expect_remaining(ended, false, false);

  const auto id = here.trust("https://id.example");
  here.make(third_key);
  const auto dropped = here.send("PUT", token_at(third_key), token_body("ci", R"("aonbharr:read")"));
  ASSERT_EQ(dropped.result_int(), 200u) << dropped.body();
  expect_remaining(dropped, false, true);
  const auto issuer_ended = here.send("DELETE", issuer_at(id));
  ASSERT_EQ(issuer_ended.result_int(), 200u) << issuer_ended.body();
  expect_remaining(issuer_ended, false, false);
  EXPECT_FALSE(object_of(here.send("PUT", token_at(second_key), token_body("reader", R"("aonbharr:read")"))).contains("remaining"))
      << "a change that takes nothing away";
}

TEST(ServeAdministratorsApi, AnUnreadableRecordIsListedByKeyAndCanBeWithdrawn) {
  OfAdministrators here;
  here.make(first_key);
  here.space.entries[stored_token('c')] = {node::administrator_format + 1};
  EXPECT_EQ(here.listed(administrators_route), (std::vector<std::string>{first_key, third_key}));
  const auto got = here.read(token_at(third_key));
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  EXPECT_EQ(object_of(got), (json::object{{"key", third_key}, {"unreadable", true}}));
  const auto listed = object_of(here.read(administrators_route));
  EXPECT_EQ(listed.at("items").as_array().at(1).as_object(), object_of(got));
  expect_error(here.send("PUT", token_at(third_key), token_body("ci")), 400, "invalid");

  ASSERT_EQ(here.send("DELETE", token_at(third_key)).result_int(), 200u);
  EXPECT_EQ(here.listed(administrators_route), std::vector<std::string>{first_key});

  here.space.entries[node::issuer_key(node::IssuerIdentity{9})] = {node::administrator_format + 1};
  EXPECT_EQ(here.listed(issuers_route, "id"), std::vector<std::string>{"09000000000000000000000000000000"});
}

TEST(ServeAdministratorsApi, IfHeldIsRefusedUntilItCanBeKeptAndNothingIsWritten) {
  OfAdministrators here;
  here.make(first_key);
  const auto guarded = admin + "If-Held: \"x\"\r\n";
  for (const auto& got : {here.send("PUT", token_at(first_key), token_body("ci"), guarded), here.send("DELETE", token_at(first_key), {}, guarded),
                          here.send("POST", issuers_route, issuer_body("https://id.example"), guarded)}) {
    expect_error(got, 400, "aonbharr.if_held");
    EXPECT_NE(got.body().find("If-Held"), std::string::npos) << got.body();
  }
  EXPECT_EQ(here.space.writes.size(), 1u);
}

TEST(ServeAdministratorsApi, IfMatchIsRefusedOnAMergedRecord) {
  OfAdministrators here;
  here.make(first_key);
  for (const auto& got : {here.send("PUT", token_at(first_key), token_body("ci"), admin + "If-Match: *\r\n"),
                          here.send("DELETE", token_at(first_key), {}, admin + "If-Match: \"x\"\r\n")}) {
    expect_error(got, 412, "aonbharr.merged");
    EXPECT_NE(got.body().find("If-Held"), std::string::npos) << got.body();
  }
  EXPECT_EQ(here.space.writes.size(), 1u);
}

TEST(ServeAdministratorsApi, WhileTheCopyIsNotWholeReadsAreAskedAgainAndWritesSaySo) {
  OfAdministrators here;
  here.make(first_key);
  here.lacking = "still catching up";
  for (const auto& got : {here.read(administrators_route), here.read(token_at(first_key)), here.read(token_at(second_key)), here.read(issuers_route)}) {
    expect_error(got, 503, "busy");
    EXPECT_NE(got.body().find("still catching up"), std::string::npos) << got.body();
    EXPECT_FALSE(field(got, Field::retry_after).empty());
  }
  const auto made = here.send("PUT", token_at(second_key), token_body("ci"));
  EXPECT_EQ(made.result_int(), 200u) << "whether it is new cannot be told: " << made.body();
  EXPECT_FALSE(object_of(made).at("whole").as_bool());
  const auto ended = here.send("DELETE", token_at(first_key));
  EXPECT_EQ(ended.result_int(), 200u) << ended.body();
  EXPECT_FALSE(object_of(ended).at("whole").as_bool());
  EXPECT_EQ(here.markers(), 1u);
  here.lacking.reset();
  EXPECT_EQ(here.listed(administrators_route), std::vector<std::string>{second_key});
  EXPECT_FALSE(object_of(here.send("DELETE", token_at(second_key))).contains("whole"));
}

TEST(ServeAdministratorsApi, AnIssuerIsMadeUnderTheIdentityDrawnAndItsUrlIsNotTrustedTwiceHere) {
  OfAdministrators here;
  const auto made = here.send("POST", issuers_route, issuer_body("https://id.example"));
  ASSERT_EQ(made.result_int(), 201u) << made.body();
  EXPECT_EQ(field(made, Field::location), issuer_at(first_issuer));
  EXPECT_EQ(object_of(made), (json::object{{"id", first_issuer}, {"url", "https://id.example"}, {"root", root_pem}}));
  EXPECT_EQ(object_of(here.read(issuer_at(first_issuer))), object_of(made));

  const auto twice = here.send("POST", issuers_route, issuer_body("https://id.example"));
  expect_error(twice, 409, "duplicate");
  EXPECT_NE(twice.body().find(first_issuer), std::string::npos) << twice.body();
  EXPECT_EQ(here.space.writes.size(), 1u);

  const auto changed = here.send("PUT", issuer_at(first_issuer), issuer_body("https://id.example", root_pem + root_pem));
  ASSERT_EQ(changed.result_int(), 200u) << changed.body();
  EXPECT_EQ(text_at(object_of(changed), "root"), root_pem + root_pem);
  expect_error(here.send("PUT", issuer_at(second_issuer), issuer_body("https://other.example")), 404, "not_found");

  ASSERT_EQ(here.send("DELETE", issuer_at(first_issuer)).result_int(), 200u);
  expect_error(here.read(issuer_at(first_issuer)), 404, "aonbharr.withdrawn");
  expect_error(here.send("PUT", issuer_at(first_issuer), issuer_body("https://id.example")), 409, "aonbharr.withdrawn");
  EXPECT_EQ(here.trust("https://id.example"), second_issuer) << "trusted again under a new identity";
  EXPECT_EQ(here.listed(issuers_route, "id"), std::vector<std::string>{second_issuer});
}

TEST(ServeAdministratorsApi, TwoIssuersOfOneUrlMadeApartBothStandAndAreMarked) {
  OfAdministrators here;
  here.space.entries[node::issuer_key(node::IssuerIdentity{1})] = node::encode(node::TrustedIssuer{"https://id.example", root_pem});
  here.space.entries[node::issuer_key(node::IssuerIdentity{2})] = node::encode(node::TrustedIssuer{"https://id.example", root_pem + root_pem});
  here.space.entries[node::issuer_key(node::IssuerIdentity{3})] = node::encode(node::TrustedIssuer{"https://other.example", root_pem});
  const auto got = here.read(issuers_route);
  ASSERT_EQ(got.result_int(), 200u) << got.body();
  const auto items = object_of(got).at("items").as_array();
  ASSERT_EQ(items.size(), 3u);
  EXPECT_EQ(items.at(0).at("same_url").as_array(), (json::array{second_issuer}));
  EXPECT_EQ(items.at(1).at("same_url").as_array(), (json::array{first_issuer}));
  EXPECT_FALSE(items.at(2).as_object().contains("same_url"));
  EXPECT_EQ(object_of(here.read(issuer_at(first_issuer))).at("same_url").as_array(), (json::array{second_issuer}));
}

TEST(ServeAdministratorsApi, AKeyOrBodyOfTheWrongFormAsksNothing) {
  OfAdministrators here;
  for (const auto& key : {std::string(64, 'A'), std::string(63, 'a'), std::string(65, 'a'), std::string(63, 'a') + "g"})
    expect_error(here.send("PUT", token_at(key), token_body("ci")), 400, "invalid", key);
  expect_error(here.read(issuer_at("01")), 404, "not_found");
  const std::string at_edge(node::administrator_text_max, 's');
  for (const auto& body :
       {token_body("ci", R"("aonbharr:write")"), token_body(at_edge + "s"), token_body(""), token_body("ci", R"("aonbharr:read")", at_edge + "n"),
        R"({"subject":"ci","scopes":["aonbharr:read"],"key":")" + first_key + R"("})", std::string(R"({"name":"CI","scopes":[]})")})
    expect_error(here.send("PUT", token_at(first_key), body), 400, "invalid", body);
  for (const auto& body : {issuer_body("http://id.example"), issuer_body("https://id.example", std::string(node::issuer_root_max + 1, 'r')),
                           std::string(R"({"url":"https://id.example"})")})
    expect_error(here.send("POST", issuers_route, body), 400, "invalid", body.substr(0, 60));
  EXPECT_TRUE(here.space.writes.empty());
  expect_error(here.send("PUT", token_at(first_key), token_body("ci", R"("aonbharr:read")", std::string(2 << 20, 'n'))), 413, "invalid");
  EXPECT_TRUE(here.space.writes.empty());

  EXPECT_EQ(here.send("PUT", token_at(first_key), token_body(at_edge, R"("aonbharr:read")", at_edge)).result_int(), 201u) << "at the record's bound";
  EXPECT_EQ(here.send("POST", issuers_route, issuer_body("https://id.example", std::string(node::issuer_root_max, 'r'))).result_int(), 201u);
  EXPECT_EQ(here.send("PUT", token_at(second_key), R"({"subject":"ci","scopes":[]})").result_int(), 201u) << "a name is not needed, nor a scope";
}

TEST(ServeAdministratorsApi, OnlyAnAdministratorReadsOrWrites) {
  OfAdministrators here;
  here.make(first_key);
  EXPECT_EQ(here.send("GET", administrators_route, {}, admin_alone).result_int(), 200u);
  for (const auto& target : {administrators_route, token_at(first_key), issuers_route}) {
    expect_error(here.send("GET", target, {}, reader), 403, "forbidden", target);
    expect_error(here.send("GET", target, {}, nobody), 403, "forbidden", target);
    expect_error(here.send("GET", target, {}, ""), 401, "unauthorized", target);
  }
  expect_error(here.send("PUT", token_at(second_key), token_body("ci"), reader), 403, "forbidden");
  expect_error(here.send("DELETE", token_at(first_key), {}, reader), 403, "forbidden");
  expect_error(here.send("POST", issuers_route, issuer_body("https://id.example"), reader), 403, "forbidden");
  EXPECT_EQ(here.space.writes.size(), 1u);
}

TEST(ServeAdministratorsApi, WhatCannotBeReadOrIsNotKnownWrittenIsAskedAgain) {
  OfAdministrators here;
  here.make(first_key);
  const auto expect_again = [](const Answer& got, const std::string& code) {
    expect_error(got, 503, code);
    EXPECT_FALSE(field(got, Field::retry_after).empty());
  };
  here.space.lose_writes = true;
  expect_again(here.send("PUT", token_at(first_key), token_body("ci", R"("aonbharr:read")")), "timed_out");
  expect_again(here.send("DELETE", token_at(first_key)), "timed_out");
  here.space.lose_writes = false;
  here.space.unreadable = true;
  expect_again(here.read(administrators_route), "busy");
  expect_again(here.send("PUT", token_at(first_key), token_body("ci")), "busy");
  here.space.unreadable = false;
  here.api->stop();
  expect_again(here.read(administrators_route), "busy");
  expect_again(here.send("DELETE", token_at(first_key)), "busy");
}

TEST(ServeAdministratorsApi, TheListsArePagedInTheOrderOfTheirKeys) {
  OfAdministrators here;
  here.make(second_key);
  here.make(first_key);
  EXPECT_EQ(here.listed(administrators_route), (std::vector<std::string>{first_key, second_key}));
  const auto page = object_of(here.read(administrators_route + "?limit=1"));
  EXPECT_EQ(page.at("items").as_array().size(), 1u);
  EXPECT_EQ(here.listed(administrators_route + "?limit=1&cursor=" + text_at(page, "next")), std::vector<std::string>{second_key});
  EXPECT_EQ(here.listed(administrators_route + "?filter[subject]=ci"), (std::vector<std::string>{first_key, second_key}));
  expect_error(here.read(administrators_route + "?sort=scopes"), 400, "invalid");
}

// The design's "the document describes every answer": admin/openapi.json names each route at its scope
// with the answers it succeeds with (every refusal is the contract's Error), the kit serves what it says,
// and what is asked and answered is in the shapes it promises, a short spread and a copy not whole
// included.
TEST(ServeAdministratorsApi, TheDocumentDescribesEveryRouteAndWhatItAnswers) {
  OfAdministrators here;
  const auto document = admin_document();
  const auto served = object_of(here.read("/api/v1/openapi.json"));
  const std::vector<std::tuple<std::string, std::string, std::vector<std::string>>> routes{{"/administrators", "get", {"200"}},
                                                                                           {"/administrators/{key}", "get", {"200"}},
                                                                                           {"/administrators/{key}", "put", {"200", "201"}},
                                                                                           {"/administrators/{key}", "delete", {"200"}},
                                                                                           {"/issuers", "get", {"200"}},
                                                                                           {"/issuers", "post", {"200", "201"}},
                                                                                           {"/issuers/{id}", "get", {"200"}},
                                                                                           {"/issuers/{id}", "put", {"200"}},
                                                                                           {"/issuers/{id}", "delete", {"200"}}};
  const auto& paths = document.at("paths").as_object();
  for (const auto& [path, method, statuses] : routes) {
    ASSERT_TRUE(paths.contains(path)) << path;
    ASSERT_TRUE(paths.at(path).as_object().contains(method)) << path << " " << method;
    const auto& operation = paths.at(path).at(method).as_object();
    EXPECT_EQ(text_at(operation, "x-scope"), admin_scope) << path << " " << method;
    std::vector<std::string> answers;
    for (const auto& [status, unused] : operation.at("responses").as_object())
      if (status != "default") answers.push_back(status);
    EXPECT_EQ(answers, statuses) << path << " " << method;
    const auto& there = served.at("paths").at("/api/v1" + path).at(method).as_object();
    for (const auto& status : statuses) {
      EXPECT_EQ(there.at("responses").at(status), operation.at("responses").at(status)) << path << " " << method << " " << status;
      if (method != "get") {
        EXPECT_TRUE(operation.at("responses").at(status).at("headers").as_object().contains("Tir-Spread")) << path << " " << method;
      }
    }
    if (method == "put" || method == "post") {
      EXPECT_TRUE(operation.contains("requestBody")) << path << " " << method;
    }
  }
  EXPECT_TRUE(paths.at("/issuers").at("post").at("responses").at("201").at("headers").as_object().contains("Location"));
  // The key is the token's SHA3-256, as the route reads it: a document that named another hash would have an
  // operator register a token that never signs in, as both are 64 hex digits.
  const auto& parameters = document.at("components").at("parameters").as_object();
  EXPECT_NE(text_at(parameters.at("key").as_object(), "description").find("SHA3-256"), std::string::npos);
  EXPECT_NE(text_at(document.at("components").at("schemas").at("AdministratorToken").at("properties").at("key").as_object(), "description").find("SHA3-256"),
            std::string::npos);

  const auto& schemas = document.at("components").at("schemas").as_object();
  const auto shape = [&](const json::value& schema) -> const json::object& {
    const auto& given = schema.as_object();
    if (const auto* reference = given.if_contains("$ref")) {
      const std::string whole(reference->as_string());
      return schemas.at(whole.substr(whole.rfind('/') + 1)).as_object();
    }
    return given;
  };
  const auto answer_of = [&](const std::string& path, const std::string& method, const std::string& status) -> const json::object& {
    return shape(paths.at(path).at(method).at("responses").at(status).at("content").at("application/json").at("schema"));
  };
  const auto fits = [&](const json::object& value, const json::object& promised, const std::string& what) {
    for (const auto& [name, unused] : value) EXPECT_TRUE(promised.at("properties").as_object().contains(name)) << what << " does not document " << name;
    for (const auto& name : promised.at("required").as_array()) EXPECT_TRUE(value.contains(name.as_string())) << what << " promises " << name;
  };
  const auto asked = [&](const std::string& path, const std::string& method, const std::string& body, const std::string& what) {
    fits(json::parse(body).value().as_object(), shape(paths.at(path).at(method).at("requestBody").at("content").at("application/json").at("schema")), what);
  };

  asked("/administrators/{key}", "put", token_body("ci"), "a token asked for");
  asked("/issuers", "post", issuer_body("https://id.example"), "an issuer asked for");
  asked("/issuers/{id}", "put", issuer_body("https://id.example"), "an issuer changed");
  here.make(first_key);
  fits(object_of(here.read(token_at(first_key))), answer_of("/administrators/{key}", "get", "200"), "a token");
  const auto page = object_of(here.read(administrators_route));
  fits(page, answer_of("/administrators", "get", "200"), "the tokens' page");
  fits(page.at("items").at(0).as_object(), schemas.at("AdministratorToken").as_object(), "a token listed");
  const auto id = here.trust("https://id.example");
  fits(object_of(here.read(issuer_at(id))), answer_of("/issuers/{id}", "get", "200"), "an issuer");
  const auto issuers = object_of(here.read(issuers_route));
  fits(issuers, answer_of("/issuers", "get", "200"), "the issuers' page");
  fits(issuers.at("items").at(0).as_object(), schemas.at("Issuer").as_object(), "an issuer listed");

  // A write short of its spread, on a copy that is not whole, that may take the last administrator away.
  here.space.held = 2;
  here.lacking = "still catching up";
  fits(object_of(here.send("PUT", token_at(second_key), token_body("ci"))), answer_of("/administrators/{key}", "put", "200"), "a token made short");
  fits(object_of(here.send("PUT", issuer_at(id), issuer_body("https://other.example"))), answer_of("/issuers/{id}", "put", "200"), "an issuer changed short");
  fits(object_of(here.send("POST", issuers_route, issuer_body("https://third.example"))), answer_of("/issuers", "post", "200"), "an issuer made short");
  fits(object_of(here.send("DELETE", token_at(first_key))), answer_of("/administrators/{key}", "delete", "200"), "a token withdrawn");
  fits(object_of(here.send("DELETE", issuer_at(id))), answer_of("/issuers/{id}", "delete", "200"), "an issuer withdrawn");
}

}  // namespace
}  // namespace aonbharr::serve::test
