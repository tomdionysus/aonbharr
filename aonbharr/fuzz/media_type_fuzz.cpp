//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// An upload's Content-Type. Nothing may escape the reader, what it passes can stand in a header and
// has a type and a subtype, and another parameter after a media type leaves it one.

#include <algorithm>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/serve/media_type.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using aonbharr::serve::is_media_type;

void check(std::span<const uint8_t> data) {
  const std::string text(data.begin(), data.end());
  const bool taken = is_media_type(text);
  if (taken != is_media_type(text + "; a=\"b\"")) {
    // Space at the end belongs to the parameter after it, and an open quoted string may be closed by it.
    const bool open = text.ends_with(' ') || text.ends_with('\t') || text.find('"') != std::string::npos;
    if (taken || !open) throw std::logic_error("media type: a parameter after it changed what it is");
  }
  if (!taken) return;
  if (!std::all_of(text.begin(), text.end(), [](char c) { return c == '\t' || (c >= ' ' && c <= '~'); }))
    throw std::logic_error("media type: one that cannot stand in a header");
  const auto slash = text.find('/');
  if (slash == 0 || slash == std::string::npos || slash + 1 == text.size()) throw std::logic_error("media type: one without a type or a subtype");
}

std::vector<dannan::net::Bytes> seeds() {
  std::vector<dannan::net::Bytes> out;
  for (const std::string_view field : {"text/plain", "text/html; charset=\"utf-8\"", "a/b;c=\"x\\\"y\";;d=e", "a/b;c=\"open", "nonsense"})
    out.emplace_back(field.begin(), field.end());
  return out;
}

const dannan::fuzz::Registration registration("media_type", check, seeds);

}  // namespace
