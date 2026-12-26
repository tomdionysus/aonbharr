//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The value of a decided claim, through the decoder. Only BadTenant may escape it, and a claim has one
// encoding.

#include <algorithm>
#include <span>
#include <stdexcept>
#include <vector>

#include "aonbharr/names/claim_record.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::names;

void check(std::span<const uint8_t> data) {
  ClaimRecord claim;
  try {
    claim = decode_claim(data);
  } catch (const BadTenant&) {
    return;
  }
  const dannan::net::Bytes again = encode_claim(claim);
  if (!std::equal(again.begin(), again.end(), data.begin(), data.end())) throw std::logic_error("claim: a second encoding");
}

std::vector<dannan::net::Bytes> seeds() { return {encode_claim({{1}, "made", {1}}), encode_claim({{2}, "host/*.acme.org", {1, 2, 3}})}; }

const dannan::fuzz::Registration registration("claim_record", check, seeds);

}  // namespace
