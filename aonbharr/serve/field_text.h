//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The pieces of a header field's text that more than one of our readers takes: what a token is made
// of, a name in any case, and a field's lines as the one value they stand for. Pure code.

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aonbharr::serve {

// One request line or header line, as nginx's large_client_header_buffers bounds it by default; the
// operator's setting, http.header_line_bytes.
inline constexpr std::size_t header_line_default_bytes = 8192;

inline bool digit(char c) { return c >= '0' && c <= '9'; }
inline char lowered(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

// RFC 9110 5.6.2.
inline bool token_character(char c) {
  if (digit(c) || (lowered(c) >= 'a' && lowered(c) <= 'z')) return true;
  return c != 0 && std::string_view("!#$%&'*+-.^_`|~").find(c) != std::string_view::npos;
}
inline bool is_token(std::string_view text) { return !text.empty() && std::all_of(text.begin(), text.end(), token_character); }

inline std::string_view without_leading(std::string_view text, std::string_view any_of) {
  text.remove_prefix(std::min(text.find_first_not_of(any_of), text.size()));
  return text;
}
inline std::string_view without_trailing(std::string_view text, std::string_view any_of) {
  const std::size_t last = text.find_last_not_of(any_of);
  return text.substr(0, last == std::string_view::npos ? 0 : last + 1);
}

// A field's lines as one (RFC 9110 5.3), or nothing past `max_bytes`.
inline std::optional<std::string> combined(const std::vector<std::string_view>& lines, std::size_t max_bytes) {
  std::string out;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    if (lines[i].size() > max_bytes) return std::nullopt;
    if (i > 0) out += ", ";
    out += lines[i];
    if (out.size() > max_bytes) return std::nullopt;
  }
  return out;
}

// The next element of a comma-separated list, taken off the front of `rest` without the space around
// it; an empty one is the caller's to pass over (RFC 9110 5.6.1.2). A comma inside a quoted string
// divides it too, so this is for lists whose values hold none.
inline std::string_view take_element(std::string_view& rest) {
  const std::size_t end = std::min(rest.find(','), rest.size());
  const auto element = without_trailing(without_leading(rest.substr(0, end), " \t"), " \t");
  rest.remove_prefix(std::min(end + 1, rest.size()));
  return element;
}

}  // namespace aonbharr::serve
