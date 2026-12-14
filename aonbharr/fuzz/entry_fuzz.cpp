//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A stored namespace entry, through the decoder. Only BadEntry may escape it, and an entry has one
// encoding: whatever it accepts encodes back to exactly the bytes it read.

#include <algorithm>
#include <span>
#include <stdexcept>
#include <vector>

#include "aonbharr/names/entry.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::names;

void check(std::span<const uint8_t> data) {
  Entry entry;
  try {
    entry = decode_entry(data);
  } catch (const BadEntry&) {
    return;
  }
  const dannan::net::Bytes again = encode(entry);
  if (!std::equal(again.begin(), again.end(), data.begin(), data.end())) throw std::logic_error("entry: a second encoding");
}

std::vector<dannan::net::Bytes> seeds() {
  Entry plain;
  plain.content.id.assign(32, 0x11);
  plain.content.length = 10000;
  plain.content.sha256.fill(0x22);
  plain.media_type = "text/html";
  plain.modified = 1765000000;
  plain.cache.immutable = true;
  plain.cache.max_age = 31536000;
  plain.principal = "key:deploy";
  plain.upload.fill(0x66);

  Entry wide = plain;
  wide.content.id.assign(48, 0x33);
  wide.gzip = Representation{dannan::net::Bytes(48, 0x44), 3000, {}};
  wide.access = Access::authorised;
  wide.cache = {.inherit = true};
  wide.media_type = "text/plain; charset=utf-8";
  return {encode(plain), encode(wide)};
}

const dannan::fuzz::Registration registration("entry", check, seeds);

}  // namespace
