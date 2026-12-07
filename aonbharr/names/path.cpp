//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/path.h"

#include <string_view>
#include <vector>

namespace aonbharr::names {
namespace {

// RFC 3986 3.3: a character that may stand in a segment as itself. `%` and `/` are not among them:
// as themselves they are syntax, so their escapes are kept.
bool segment_character(unsigned char c) {
  if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return true;
  return std::string_view("-._~!$&'()*+,;=:@").find(static_cast<char>(c)) != std::string_view::npos;
}

inline constexpr char upper_hex[] = "0123456789ABCDEF";

bool control(unsigned char c) { return c < 0x20 || c == 0x7f; }

int hex_value(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// RFC 3986 6.2.2.1 and 6.2.2.2, and the refusals of characters.
std::string normalise_escapes(std::string_view path) {
  std::string out;
  out.reserve(path.size());
  for (std::size_t i = 0; i < path.size();) {
    const auto c = static_cast<unsigned char>(path[i]);
    if (c != '%') {
      if (control(c)) throw BadPath("path: a control byte");
      if (c != '/' && !segment_character(c)) throw BadPath("path: a character a path may not carry");
      out += static_cast<char>(c);
      ++i;
      continue;
    }
    if (i + 2 >= path.size()) throw BadPath("path: a malformed escape");
    const int high = hex_value(path[i + 1]);
    const int low = hex_value(path[i + 2]);
    if (high < 0 || low < 0) throw BadPath("path: a malformed escape");
    const auto value = static_cast<unsigned char>(high * 16 + low);
    if (control(value)) throw BadPath("path: a control byte");
    if (segment_character(value)) {
      out += static_cast<char>(value);
    } else {
      out += '%';
      out += upper_hex[value >> 4];
      out += upper_hex[value & 0x0f];
    }
    i += 3;
  }
  return out;
}

}  // namespace

std::string normalise_path(std::string_view path) {
  if (path.size() > 3 * path_max_bytes) throw BadPath("path: past the input bound");
  if (path.empty() || path.front() != '/') throw BadPath("path: no leading slash");
  const std::string escaped = normalise_escapes(path);

  // RFC 3986 5.2.4 over whole segments, made strict: an empty segment is refused but for the last
  // (a trailing slash), and so is a `..` above the root.
  std::vector<std::string_view> kept;
  bool trailing = false;
  const std::string_view rest = std::string_view(escaped).substr(1);
  std::size_t start = 0;
  while (true) {
    const std::size_t end = rest.find('/', start);
    const bool last = end == std::string_view::npos;
    const std::string_view segment = rest.substr(start, last ? std::string_view::npos : end - start);
    if (segment.empty()) {
      if (!last) throw BadPath("path: an empty segment");
      trailing = true;
    } else if (segment == ".") {
      trailing = last;
    } else if (segment == "..") {
      if (kept.empty()) throw BadPath("path: above the root");
      kept.pop_back();
      trailing = last;
    } else {
      kept.push_back(segment);
      trailing = false;
    }
    if (last) break;
    start = end + 1;
  }

  std::string out = "/";
  for (std::size_t i = 0; i < kept.size(); ++i) {
    if (i > 0) out += '/';
    out += kept[i];
  }
  if (trailing && !kept.empty()) out += '/';
  if (out.size() > path_max_bytes) throw BadPath("path: past the bound");
  return out;
}

}  // namespace aonbharr::names
