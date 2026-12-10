//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/media_type.h"

namespace aonbharr::serve {

namespace {

// RFC 9110 5.6.2.
bool token_character(char c) {
  if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) return true;
  return c != 0 && std::string_view("!#$%&'*+-.^_`|~").find(c) != std::string_view::npos;
}
bool visible(char c) { return c == '\t' || (c >= ' ' && c <= '~'); }

// Each takes what it names off the front of `text`, and says whether it was there.
bool take(std::string_view& text, char c) {
  if (!text.starts_with(c)) return false;
  text.remove_prefix(1);
  return true;
}
bool take_token(std::string_view& text) {
  std::size_t length = 0;
  while (length < text.size() && token_character(text[length])) ++length;
  text.remove_prefix(length);
  return length != 0;
}
void skip_space(std::string_view& text) {
  while (take(text, ' ') || take(text, '\t')) {
  }
}
// RFC 9110 5.6.4, its opening quote already taken.
bool take_quoted(std::string_view& text) {
  while (!text.empty()) {
    if (take(text, '"')) return true;
    take(text, '\\');
    if (text.empty() || !visible(text.front())) return false;
    text.remove_prefix(1);
  }
  return false;
}

}  // namespace

bool is_media_type(std::string_view text) {
  if (!take_token(text) || !take(text, '/') || !take_token(text)) return false;
  while (!text.empty()) {
    skip_space(text);
    if (!take(text, ';')) return false;
    skip_space(text);
    if (text.empty() || text.front() == ';') continue;  // an empty parameter
    if (!take_token(text) || !take(text, '=')) return false;
    if (take(text, '"') ? !take_quoted(text) : !take_token(text)) return false;
  }
  return true;
}

}  // namespace aonbharr::serve
