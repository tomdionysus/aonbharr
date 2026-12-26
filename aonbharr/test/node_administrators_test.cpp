//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// TODO/2026-12-26-cluster-conformance.md, "Administrators", and the cluster design's 3.8: a right taken
// away on one side of a cut does not come back, whatever the other side wrote. The records are untrusted
// bytes: what cannot be read whole grants nothing.

#include <gtest/gtest.h>

#include <map>
#include <string>

#include "aonbharr/node/administrators.h"

namespace aonbharr::node {
namespace {

using dannan::net::Bytes;

const Bytes digest(32, 0xab);
const IssuerIdentity identity{1, 2, 3};

dannan::admin::Token deploy() {
  dannan::admin::Token out;
  out.subject = "deploy";
  out.name = "The deployer";
  out.digest = digest;
  out.scopes = {"aonbharr:read", "aonbharr:admin"};
  return out;
}

TEST(NodeAdministrators, ATokenAndAnIssuerAreReadAsTheyWereWritten) {
  const TrustedIssuer issuer{"https://id.example", "-----BEGIN CERTIFICATE-----"};
  const auto held = administrators_of({{token_key(digest), encode(deploy())}, {issuer_key(identity), encode(issuer)}});
  ASSERT_EQ(held.tokens.size(), 1u);
  EXPECT_EQ(held.tokens[0].subject, "deploy");
  EXPECT_EQ(held.tokens[0].name, "The deployer");
  EXPECT_EQ(held.tokens[0].digest, digest);
  EXPECT_EQ(held.tokens[0].scopes, deploy().scopes);
  EXPECT_EQ(held.issuers, std::vector<TrustedIssuer>{issuer});
  EXPECT_TRUE(held.refused.empty());
  EXPECT_TRUE(administrators_of({}).none());
}

TEST(NodeAdministrators, AWithdrawalWinsOverAnyChange) {
  const auto token = token_key(digest);
  const auto issuer = issuer_key(identity);
  // The value of a withdrawal that cannot be read still withdraws.
  for (const auto& value : {encode_withdrawal(), Bytes{}, Bytes{9, 9}}) {
    const auto held = administrators_of(
        {{token, encode(deploy())}, {withdrawn_key(token), value}, {issuer, encode(TrustedIssuer{"https://id.example", ""})}, {withdrawn_key(issuer), value}});
    EXPECT_TRUE(held.none());
    EXPECT_TRUE(held.refused.empty());
  }
}

TEST(NodeAdministrators, WhatCannotBeReadGrantsNothingAndIsNamed) {
  const auto good = encode(deploy());
  auto longer = good;
  longer.push_back(0);
  auto newer = good;
  newer[0] = administrator_format + 1;
  const Bytes cut(good.begin(), good.end() - 1);
  for (const auto& bad : {longer, newer, cut, Bytes{}}) {
    const auto held = administrators_of({{token_key(digest), bad}});
    EXPECT_TRUE(held.none());
    EXPECT_EQ(held.refused, std::vector<std::string>{token_key(digest)});
  }
  // One identity has one key: another spelling of it is not a second.
  const auto upper = "token/" + std::string(64, 'A');
  EXPECT_EQ(administrators_of({{upper, good}}).refused, std::vector<std::string>{upper});
  EXPECT_EQ(administrators_of({{"token/ab", good}}).refused.size(), 1u);
  EXPECT_EQ(administrators_of({{"other", good}}).refused.size(), 1u);
}

TEST(NodeAdministrators, WhatCouldNotBeReadIsNotWritten) {
  auto nobody = deploy();
  nobody.subject.clear();
  EXPECT_THROW(encode(nobody), BadAdministrator);
  auto many = deploy();
  many.scopes.assign(administrator_scopes_max + 1, "aonbharr:read");
  EXPECT_THROW(encode(many), BadAdministrator);
  auto line = deploy();
  line.subject = "deploy\nroot";
  EXPECT_THROW(encode(line), BadAdministrator);
  EXPECT_THROW(encode(TrustedIssuer{"http://id.example", ""}), BadAdministrator);
  EXPECT_THROW(token_key(Bytes(31, 1)), BadAdministrator);
}

}  // namespace
}  // namespace aonbharr::node
