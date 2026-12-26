//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// An administrator's stored record, as a token's and as an issuer's. Only BadAdministrator may escape, and
// a record has one encoding: whatever is accepted encodes back to exactly the bytes read.

#include <algorithm>
#include <span>
#include <stdexcept>
#include <vector>

#include "aonbharr/node/administrators.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::node;

template <typename Decode>
void check_as(std::span<const uint8_t> data, const Decode& decode) {
  dannan::net::Bytes again;
  try {
    again = encode(decode(data));
  } catch (const BadAdministrator&) {
    return;
  }
  if (!std::equal(again.begin(), again.end(), data.begin(), data.end())) throw std::logic_error("administrator: a second encoding");
}

void check(std::span<const uint8_t> data) {
  const dannan::net::Bytes digest(32, 1);
  check_as(data, [&digest](std::span<const uint8_t> bytes) { return decode_token(digest, bytes); });
  check_as(data, [](std::span<const uint8_t> bytes) { return decode_issuer(bytes); });
}

std::vector<dannan::net::Bytes> seeds() {
  dannan::admin::Token token;
  token.subject = "deploy";
  token.scopes = {"aonbharr:read", "aonbharr:admin"};
  auto named = token;
  named.name = "The deployer";
  return {encode(token), encode(named), encode(TrustedIssuer{"https://id.example", ""}), encode(TrustedIssuer{"https://id.example", "a root"})};
}

const dannan::fuzz::Registration registration("administrator", check, seeds);

}  // namespace
