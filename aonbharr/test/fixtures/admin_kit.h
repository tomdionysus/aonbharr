//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Who asks the admin API and what a refusal of it is: tokens by the scopes they grant, and the contract's
// error (../tir-admin/docs/admin-api.md, "Errors"). What the tests of every admin route stand on.

#include <gtest/gtest.h>

#include <boost/asio/post.hpp>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/serve/admin_api.h"
#include "aonbharr/test/fixtures/keys.h"
#include "aonbharr/test/fixtures/serving.h"
#include "dannan/admin/api.h"

namespace aonbharr::serve::test {

inline const std::string reader = "Authorization: Bearer reader\r\n";
inline const std::string admin = "Authorization: Bearer admin\r\n";
inline const std::string admin_alone = "Authorization: Bearer admin-alone\r\n";
inline const std::string nobody = "Authorization: Bearer scopeless\r\n";
inline const std::string tenants_route = "/api/v1/tenants";
inline const std::string console = "https://console.example";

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

// The contract's error: its status, its code, the envelope alone and no-store.
inline void expect_error(const Answer& got, unsigned status, const std::string& code, const std::string& context = {}) {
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

}  // namespace aonbharr::serve::test
