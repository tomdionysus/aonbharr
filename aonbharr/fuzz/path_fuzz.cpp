//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A request path, through the normaliser. Only BadPath may escape it; whatever it accepts is in
// normal form: a leading slash, within the bound, no empty or dot segment, only characters a path
// carries, and normalising it again changes nothing.

#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/path.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::names;

void fail(const char* what) { throw std::logic_error(std::string("path: ") + what); }

bool carried(char c) {
  if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return true;
  return std::string_view("-._~!$&'()*+,;=:@/%").find(c) != std::string_view::npos;
}

void check(std::span<const uint8_t> data) {
  const std::string_view input(reinterpret_cast<const char*>(data.data()), data.size());
  std::string out;
  try {
    out = normalise_path(input);
  } catch (const BadPath&) {
    return;
  }
  if (out.empty() || out.front() != '/') fail("no leading slash");
  if (out.size() > path_max_bytes) fail("past the bound");
  if (out.find("//") != std::string::npos) fail("an empty segment");
  const std::string ended = out + "/";
  if (ended.find("/./") != std::string::npos || ended.find("/../") != std::string::npos) fail("a dot-segment");
  for (const char c : out)
    if (!carried(c)) fail("a character a path does not carry");
  if (normalise_path(out) != out) fail("not idempotent");
}

std::vector<dannan::net::Bytes> seeds() {
  std::vector<dannan::net::Bytes> out;
  for (const std::string_view text : {"/", "/docs/index.html", "/a/b/c/./../../g", "/caf%c3%a9/%7Euser/%2fx", "/a%3Ab@c!$&'()*+,;=", "/a/%2E%2E/b"})
    out.emplace_back(text.begin(), text.end());
  return out;
}

const dannan::fuzz::Registration registration("path", check, seeds);

}  // namespace
