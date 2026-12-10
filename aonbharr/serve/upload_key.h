//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Whether a request may write a path, by a key of the tenant's own (the specification, 5.4), until
// Lugh's path scopes (L1) take its place: the Authorization field (RFC 9110 11.6.2) read as a bearer
// token (RFC 6750 2.1) and held against the tenant's record, as pure code with no port.
//
// The token is `<key id>.<secret>`, the secret 32 random bytes as 43 characters of unpadded
// base64url, its one canonical spelling. The record holds a verifier, never the secret: an
// HMAC-SHA256 under the secret of the tenant's and the key's ids, so a verifier copied to another
// tenant or another id opens nothing. The secret is random and as long as the hash, so no slow hash
// is needed, and a verifier that is read gives nothing to guess at.
//
// The field is untrusted input, bounded by the request's head. Every token that opens nothing gets
// one answer, whether the id is unknown, the secret wrong, or the token some other system's.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/tenant.h"
#include "dannan/identity/secure_memory.h"

namespace aonbharr::serve {

inline constexpr std::size_t upload_secret_bytes = 32;

enum class KeyEnd : uint8_t {
  granted,
  no_token,      // 401: no Authorization, or a scheme that is not Bearer
  malformed,     // 400: more than one Authorization, or Bearer without one token (RFC 6750 2.1)
  refused,       // 401: a token that opens nothing
  out_of_scope,  // 403: a key of the tenant's, whose scope does not cover the path
};

struct KeyCheck {
  KeyEnd end = KeyEnd::no_token;
  std::string key;  // the key's id, when it is the tenant's: granted or out_of_scope

  bool operator==(const KeyCheck&) const = default;
};

// What a tenant's record keeps of a key. Throws std::invalid_argument for a secret of another size
// or an id outside the record's grammar.
std::array<uint8_t, 32> upload_key_verifier(std::string_view tenant_id, std::string_view key_id, const dannan::identity::Secret& secret);

// `authorization` is that field's lines in the order received; `path` is in normal form. Waits on
// nothing; thread-safe.
KeyCheck check_upload_key(const std::vector<std::string_view>& authorization, std::string_view tenant_id, const names::Tenant& tenant, std::string_view path);

// The status that answers a check which did not grant, and its WWW-Authenticate value (RFC 6750 3).
// Throws std::logic_error for one that did.
struct KeyRefusal {
  unsigned status = 0;
  std::string_view challenge;
};
KeyRefusal refusal(KeyEnd end);

}  // namespace aonbharr::serve
