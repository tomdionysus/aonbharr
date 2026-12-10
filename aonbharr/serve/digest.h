//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The SHA-256 a client sends with an upload, for the body to be checked against: Content-Digest
// (RFC 9530 2) and the Digest it replaced (RFC 3230 4.3.2), read from a request's field lines as
// pure code with no port.
//
// The fields are untrusted input: bounded, and refused whole when they are not what the RFC says,
// which RFC 9651 4.2 allows in place of ignoring them. A client that sent a check it got wrong is
// told, rather than served as though it had asked for none. An algorithm that is not SHA-256 is
// read past: RFC 9530 2 lets a recipient ignore any digest. Content-Digest defines no parameters,
// so a member that carries one is refused.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "dannan/identity/crypto.h"

namespace aonbharr::serve {

// The lines of one field together, as RFC 9110 5.3 combines them. A digest of every registered
// algorithm fits several times over.
inline constexpr std::size_t digest_field_max_bytes = 2048;

// What the client asked the body to be. `refused` is empty unless the request is a 400, then why,
// in words fit for the answer: it repeats nothing the client sent.
struct AskedDigest {
  std::optional<dannan::identity::Hash256> sha256;  // none: no check asked for that can be made
  std::string refused;

  bool operator==(const AskedDigest&) const = default;
};

// Each argument is that field's lines in the order received, none when it was not sent. When both
// name a SHA-256 they must agree.
AskedDigest read_digest(const std::vector<std::string_view>& content_digest, const std::vector<std::string_view>& digest);

}  // namespace aonbharr::serve
