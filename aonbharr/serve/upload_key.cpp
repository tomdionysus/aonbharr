//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/upload_key.h"

#include <algorithm>
#include <optional>
#include <stdexcept>

#include "aonbharr/names/route.h"
#include "dannan/encoding/base.h"
#include "dannan/identity/crypto.h"

namespace aonbharr::serve {

namespace {

using dannan::identity::Secret;
using dannan::identity::SecureBuffer;

constexpr std::string_view verifier_label = "aonbharr upload key 1";

bool is_bearer(std::string_view scheme) {
  constexpr std::string_view bearer = "bearer";
  return std::equal(scheme.begin(), scheme.end(), bearer.begin(), bearer.end(),
                    [](char a, char b) { return (a >= 'A' && a <= 'Z' ? static_cast<char>(a - 'A' + 'a') : a) == b; });
}

// RFC 6750 2.1: b64token = 1*( ALPHA / DIGIT / "-" / "." / "_" / "~" / "+" / "/" ) *"="
bool is_b64token(std::string_view text) {
  const std::size_t last = text.find_last_not_of('=');
  if (last == std::string_view::npos) return false;
  return std::all_of(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(last + 1), [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~' || c == '+' || c == '/';
  });
}

struct Presented {
  std::string_view id;
  Secret secret;
};

// Nothing for a token that is not one of ours.
std::optional<Presented> read_token(std::string_view token) {
  const std::size_t dot = token.find('.');
  if (dot == std::string_view::npos || !names::is_tenant_id(token.substr(0, dot))) return std::nullopt;
  const std::string_view text = token.substr(dot + 1);
  if (text.size() != (upload_secret_bytes * 8 + 5) / 6) return std::nullopt;
  auto bytes = dannan::encoding::base64url_decode<SecureBuffer>(text, dannan::encoding::Padding::none, dannan::encoding::Strictness::canonical);
  if (!bytes || bytes->size() != upload_secret_bytes) return std::nullopt;
  return Presented{token.substr(0, dot), Secret(std::move(*bytes))};
}

}  // namespace

std::array<uint8_t, 32> upload_key_verifier(std::string_view tenant_id, std::string_view key_id, const Secret& secret) {
  if (secret.size() != upload_secret_bytes) throw std::invalid_argument("upload key: the secret is not 32 bytes");
  if (!names::is_tenant_id(tenant_id) || !names::is_tenant_id(key_id)) throw std::invalid_argument("upload key: an id outside the grammar");
  // Neither id can hold a NUL, so no two pairs make the same bytes.
  std::string named(verifier_label);
  named.append(1, '\0').append(tenant_id).append(1, '\0').append(key_id);
  return dannan::identity::hmac_sha256(secret.reveal(), {reinterpret_cast<const uint8_t*>(named.data()), named.size()});
}

KeyCheck check_upload_key(const std::vector<std::string_view>& authorization, std::string_view tenant_id, const names::Tenant& tenant, std::string_view path) {
  if (authorization.empty()) return {};
  if (authorization.size() > 1) return {KeyEnd::malformed, {}};
  const std::string_view field = authorization.front();
  const std::size_t space = field.find(' ');
  if (!is_bearer(field.substr(0, space))) return {};
  const std::size_t start = field.find_first_not_of(' ', space);
  if (space == std::string_view::npos || start == std::string_view::npos || !is_b64token(field.substr(start))) return {KeyEnd::malformed, {}};

  const auto presented = read_token(field.substr(start));
  if (!presented) return {KeyEnd::refused, {}};
  // An unknown id costs the same hash and comparison as a known one with a wrong secret.
  const auto key = std::find_if(tenant.upload_keys.begin(), tenant.upload_keys.end(), [&](const names::UploadKey& one) { return one.id == presented->id; });
  const bool known = key != tenant.upload_keys.end();
  const std::array<uint8_t, 32> nothing{};
  const bool opens = dannan::identity::constant_time_equal(upload_key_verifier(tenant_id, presented->id, presented->secret), known ? key->verifier : nothing);
  if (!known || !opens) return {KeyEnd::refused, {}};
  return {names::scope_covers(key->scope, path) ? KeyEnd::granted : KeyEnd::out_of_scope, key->id};
}

KeyRefusal refusal(KeyEnd end) {
  switch (end) {
    case KeyEnd::no_token:
      return {401, R"(Bearer realm="aonbharr")"};
    case KeyEnd::malformed:
      return {400, R"(Bearer realm="aonbharr", error="invalid_request")"};
    case KeyEnd::refused:
      return {401, R"(Bearer realm="aonbharr", error="invalid_token")"};
    case KeyEnd::out_of_scope:
      return {403, R"(Bearer realm="aonbharr", error="insufficient_scope")"};
    case KeyEnd::granted:
      break;
  }
  throw std::logic_error("upload key: a granted check has no refusal");
}

}  // namespace aonbharr::serve
