//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// Who may write a path: the specification, 5.4 (Aonbharr's own upload keys until L1) and the design
// note's tenant record (a verifier, never the key; a scope matched at segment boundaries). The field
// is RFC 9110 11.6.2's Authorization, its scheme compared without case (11.1), carrying RFC 6750
// 2.1's bearer token; the refusals are RFC 6750 3 and 3.1.

#include <gtest/gtest.h>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/serve/upload_key.h"
#include "dannan/encoding/base.h"
#include "dannan/identity/crypto.h"

namespace aonbharr::serve {
namespace {

using dannan::identity::Secret;

std::vector<uint8_t> bytes_of(uint8_t fill) { return std::vector<uint8_t>(upload_secret_bytes, fill); }
Secret secret_of(uint8_t fill) { return Secret(std::span<const uint8_t>(bytes_of(fill))); }
std::string token(std::string_view id, uint8_t fill) { return std::string(id) + "." + dannan::encoding::base64url(bytes_of(fill)); }

// Tenant `site` with two keys: `ci` writes under /builds, `root` anywhere.
names::Tenant site() {
  names::Tenant tenant;
  tenant.upload_keys = {{"ci", upload_key_verifier("site", "ci", secret_of(1)), "/builds"}, {"root", upload_key_verifier("site", "root", secret_of(2)), "/"}};
  return tenant;
}
KeyCheck check(const std::vector<std::string>& lines, std::string_view path = "/builds/a", std::string_view tenant_id = "site") {
  return check_upload_key({lines.begin(), lines.end()}, tenant_id, site(), path);
}

TEST(ServeUploadKey, AKeyOpensThePathsOfItsScope) {
  EXPECT_EQ(check({"Bearer " + token("ci", 1)}, "/builds/a"), (KeyCheck{KeyEnd::granted, "ci"}));
  EXPECT_EQ(check({"Bearer " + token("ci", 1)}, "/builds"), (KeyCheck{KeyEnd::granted, "ci"}));
  EXPECT_EQ(check({"Bearer " + token("root", 2)}, "/anything/at/all"), (KeyCheck{KeyEnd::granted, "root"}));
}

TEST(ServeUploadKey, AKeyOfTheTenantsIsNamedWhenItsScopeDoesNotCoverThePath) {
  for (const std::string_view path : {"/", "/build", "/buildsmore", "/other/builds/a"}) {
    SCOPED_TRACE(path);
    EXPECT_EQ(check({"Bearer " + token("ci", 1)}, path), (KeyCheck{KeyEnd::out_of_scope, "ci"}));
  }
}

TEST(ServeUploadKey, NoTokenIsToldApartFromABadOne) {
  EXPECT_EQ(check({}), (KeyCheck{KeyEnd::no_token, ""}));
  for (const std::string field : {"Basic dXNlcjpwYXNz", "Bearerx abc", "Digest username=a", ""}) {
    SCOPED_TRACE(field);
    EXPECT_EQ(check({field}), (KeyCheck{KeyEnd::no_token, ""}));
  }
}

// RFC 9110 11.1: the scheme without case; 11.6.2: one or more spaces before the token.
TEST(ServeUploadKey, TheSchemeIsComparedWithoutCase) {
  for (const std::string scheme : {"bearer ", "BEARER ", "BeArEr   "}) {
    SCOPED_TRACE(scheme);
    EXPECT_EQ(check({scheme + token("ci", 1)}).end, KeyEnd::granted);
  }
}

TEST(ServeUploadKey, AFieldThatIsNotOneBearerTokenIsMalformed) {
  const std::string good = "Bearer " + token("ci", 1);
  EXPECT_EQ(check({good, good}), (KeyCheck{KeyEnd::malformed, ""})) << "two fields, though each is good";
  for (const std::string& field : {std::string("Bearer"), std::string("Bearer "), good + " ", good + " x", good + ",", std::string("Bearer ="),
                                   std::string("Bearer a=b"), std::string("Bearer \ta"), std::string("Bearer a\0b", 10), std::string("Bearer \xc3\xa9")}) {
    SCOPED_TRACE(dannan::encoding::hex({reinterpret_cast<const uint8_t*>(field.data()), field.size()}));
    EXPECT_EQ(check({field}), (KeyCheck{KeyEnd::malformed, ""}));
  }
}

// One answer for all of them, with no id: which keys exist is not told to one who holds none.
TEST(ServeUploadKey, EveryTokenThatOpensNothingIsRefusedAlike) {
  const std::string good = token("ci", 1);
  const std::string padded = good + "=";
  std::string respelt = good;  // 43 characters hold 258 bits: the last two must be zero
  respelt.back() = respelt.back() == 'E' ? 'F' : 'B';
  for (const std::string& text : std::vector<std::string>{token("ci", 2), token("root", 1), token("nobody", 1), token("ci", 0), token("nobody", 0), padded,
                                                          respelt, good.substr(0, good.size() - 1), good + "A", "ci.", "ci", "." + good, "CI" + good.substr(2),
                                                          "eyJhbGciOiJFUzI1NiJ9.eyJzdWIiOiJhIn0.c2ln", std::string(8000, 'a')}) {
    SCOPED_TRACE(text.substr(0, 80));
    EXPECT_EQ(check({"Bearer " + text}), (KeyCheck{KeyEnd::refused, ""}));
  }
}

TEST(ServeUploadKey, AKeyOpensNothingOfAnotherTenants) {
  // The same record under another tenant's id: a verifier copied across opens nothing.
  EXPECT_EQ(check({"Bearer " + token("ci", 1)}, "/builds/a", "other"), (KeyCheck{KeyEnd::refused, ""}));
  EXPECT_EQ(check_upload_key({"Bearer abc"}, "site", names::Tenant{}, "/a"), (KeyCheck{KeyEnd::refused, ""}));
}

TEST(ServeUploadKey, AVerifierIsOfTheSecretTheTenantAndTheKey) {
  const auto one = upload_key_verifier("site", "ci", secret_of(1));
  EXPECT_EQ(one, upload_key_verifier("site", "ci", secret_of(1)));
  EXPECT_NE(one, upload_key_verifier("site", "ci", secret_of(2)));
  EXPECT_NE(one, upload_key_verifier("site", "cj", secret_of(1)));
  EXPECT_NE(one, upload_key_verifier("sitec", "i", secret_of(1))) << "the ids are told apart, not run together";
  // Fixed, so records written by one version open under the next: HMAC-SHA256 (RFC 2104) of the
  // label and the ids, NUL between.
  const std::string named("aonbharr upload key 1\0site\0ci", 29);
  EXPECT_EQ(one, dannan::identity::hmac_sha256(bytes_of(1), {reinterpret_cast<const uint8_t*>(named.data()), named.size()}));
}

TEST(ServeUploadKey, AVerifierIsMadeOnlyOfARandomSecretsLengthAndGoodIds) {
  const std::vector<uint8_t> brief(upload_secret_bytes - 1, 1);
  EXPECT_THROW(upload_key_verifier("site", "ci", Secret(std::span<const uint8_t>(brief))), std::invalid_argument);
  EXPECT_THROW(upload_key_verifier("site", "ci", Secret()), std::invalid_argument);
  EXPECT_THROW(upload_key_verifier("Site", "ci", secret_of(1)), std::invalid_argument);
  EXPECT_THROW(upload_key_verifier("site", "", secret_of(1)), std::invalid_argument);
}

// RFC 6750 3: at least one parameter after the scheme, and no error code for a request that brought
// no token; 3.1: the status of each code. RFC 9110 15.5.2: a 401 carries a challenge.
TEST(ServeUploadKey, ARefusalHasItsStatusAndChallenge) {
  EXPECT_EQ(refusal(KeyEnd::no_token).status, 401u);
  EXPECT_EQ(refusal(KeyEnd::no_token).challenge, "Bearer realm=\"aonbharr\"");
  EXPECT_EQ(refusal(KeyEnd::malformed).status, 400u);
  EXPECT_EQ(refusal(KeyEnd::malformed).challenge, "Bearer realm=\"aonbharr\", error=\"invalid_request\"");
  EXPECT_EQ(refusal(KeyEnd::refused).status, 401u);
  EXPECT_EQ(refusal(KeyEnd::refused).challenge, "Bearer realm=\"aonbharr\", error=\"invalid_token\"");
  EXPECT_EQ(refusal(KeyEnd::out_of_scope).status, 403u);
  EXPECT_EQ(refusal(KeyEnd::out_of_scope).challenge, "Bearer realm=\"aonbharr\", error=\"insufficient_scope\"");
  EXPECT_THROW(refusal(KeyEnd::granted), std::logic_error);
}

}  // namespace
}  // namespace aonbharr::serve
