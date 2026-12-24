//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Tenants with upload keys, the fields that present them, and the JSON answers read back: what the
// tests of everything behind a key stand on.

#include <gtest/gtest.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant_entry.h"
#include "aonbharr/serve/upload_key.h"
#include "aonbharr/test/fixtures/paths_cluster.h"
#include "aonbharr/test/fixtures/serving.h"
#include "dannan/encoding/base.h"
#include "dannan/json/json.h"

namespace aonbharr::serve::test {

namespace json = dannan::json;

inline std::vector<uint8_t> secret_bytes(uint8_t fill) { return std::vector<uint8_t>(upload_secret_bytes, fill); }
inline std::string bearer(const std::string& id, uint8_t fill) {
  return "Authorization: Bearer " + id + "." + dannan::encoding::base64url(secret_bytes(fill)) + "\r\n";
}
inline const std::string root_key = bearer("root", 2);

inline names::UploadKey key_of(const std::string& tenant, const std::string& id, uint8_t fill, const std::string& scope) {
  return {id, upload_key_verifier(tenant, id, dannan::identity::Secret(std::span<const uint8_t>(secret_bytes(fill)))), scope};
}

// What names an entry of the one record `bytes`, as the loader and the intake have it.
inline dannan::identity::Hash256 digest_of_one(std::vector<uint8_t> bytes) {
  dagda::heads::Register held;
  held.value = std::move(bytes);
  return names::digest_of(held);
}

// Each tenant with two keys: `ci` (filled with 1) writes under /builds, `root` (with 2) anywhere.
inline std::shared_ptr<const names::Tenants> keyed(std::vector<std::pair<std::string, uint64_t>> bounds,
                                                   const std::function<void(names::Tenant&)>& change = {}) {
  auto out = std::make_shared<names::Tenants>(*names::test::tenants(std::move(bounds)));
  for (auto& [id, tenant] : out->records) {
    tenant.upload_keys = {key_of(id, "ci", 1, "/builds"), key_of(id, "root", 2, "/")};
    if (change) change(tenant);
    out->digests[id] = digest_of_one(names::encode(tenant));
  }
  return out;
}

inline json::object object_of(const Answer& answer) {
  const auto parsed = json::parse(answer.body());
  EXPECT_TRUE(parsed && parsed->is_object()) << answer.body();
  return parsed && parsed->is_object() ? parsed->as_object() : json::object{};
}
inline std::string text_at(const json::object& from, std::string_view name) {
  const auto* found = from.if_contains(name);
  EXPECT_TRUE(found && found->is_string()) << name;
  return found && found->is_string() ? std::string(found->as_string()) : std::string();
}

}  // namespace aonbharr::serve::test
