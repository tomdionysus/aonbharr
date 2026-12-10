//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/digest.h"

#include <algorithm>
#include <utility>

#include "dannan/encoding/base.h"

namespace aonbharr::serve {
namespace {

using dannan::encoding::Bytes;
using dannan::identity::Hash256;

constexpr std::string_view sha256_name = "sha-256";

bool lower(char c) { return c >= 'a' && c <= 'z'; }
bool digit(char c) { return c >= '0' && c <= '9'; }
char lowered(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
// RFC 9651 3.1.2, a key.
bool key_start(char c) { return lower(c) || c == '*'; }
bool key_char(char c) { return key_start(c) || digit(c) || c == '_' || c == '-' || c == '.'; }
// RFC 9110 5.6.2, a token.
bool token_char(char c) { return lower(lowered(c)) || digit(c) || std::string_view("!#$%&'*+-.^_`|~").find(c) != std::string_view::npos; }
bool base64_char(char c) { return lower(lowered(c)) || digit(c) || c == '+' || c == '/' || c == '='; }

AskedDigest refuse(std::string why) { return {std::nullopt, std::move(why)}; }

// The lines as one (RFC 9110 5.3), or nothing past the bound.
std::optional<std::string> combined(const std::vector<std::string_view>& lines) {
  std::string out;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    if (lines[i].size() > digest_field_max_bytes) return std::nullopt;
    if (i > 0) out += ", ";
    out += lines[i];
    if (out.size() > digest_field_max_bytes) return std::nullopt;
  }
  return out;
}

std::string_view without_leading(std::string_view text, std::string_view any_of) {
  text.remove_prefix(std::min(text.find_first_not_of(any_of), text.size()));
  return text;
}
std::string_view without_trailing(std::string_view text, std::string_view any_of) {
  const std::size_t last = text.find_last_not_of(any_of);
  return text.substr(0, last == std::string_view::npos ? 0 : last + 1);
}

// Padded or not (RFC 9651 4.2.7). Dannan's lenient decoder skips whitespace, which neither field
// allows inside a value, so the characters are checked first.
std::optional<Bytes> decoded(std::string_view text) {
  if (!std::all_of(text.begin(), text.end(), base64_char)) return std::nullopt;
  return dannan::encoding::base64_decode<Bytes>(text, dannan::encoding::Strictness::lenient);
}

std::optional<Hash256> hash_of(const Bytes& bytes) {
  Hash256 out;
  if (bytes.size() != out.bytes.size()) return std::nullopt;
  std::copy(bytes.begin(), bytes.end(), out.bytes.begin());
  return out;
}

// RFC 9651 4.2.2, a dictionary whose every value is a byte sequence with no parameters.
AskedDigest read_content_digest(const std::vector<std::string_view>& lines) {
  const auto field = combined(lines);
  if (!field) return refuse("Content-Digest is too long");
  const auto malformed = [] { return refuse("Content-Digest is not a list of algorithm=:base64: (RFC 9530)"); };
  AskedDigest out;
  std::string_view rest = without_trailing(without_leading(*field, " "), " ");
  while (!rest.empty()) {
    const auto key_end = static_cast<std::size_t>(std::find_if_not(rest.begin(), rest.end(), key_char) - rest.begin());
    const std::string_view key = rest.substr(0, key_end);
    rest.remove_prefix(key_end);
    if (key.empty() || !key_start(key.front()) || !rest.starts_with("=:")) return malformed();
    rest.remove_prefix(2);
    const std::size_t value_end = rest.find(':');
    if (value_end == std::string_view::npos) return malformed();
    const auto value = decoded(rest.substr(0, value_end));
    if (!value) return malformed();
    rest.remove_prefix(value_end + 1);
    if (key == sha256_name) {
      out.sha256 = hash_of(*value);
      if (!out.sha256) return refuse("Content-Digest: sha-256 is not 32 bytes");
    }
    rest = without_leading(rest, " \t");
    if (rest.empty()) break;
    if (rest.front() != ',') return malformed();
    rest = without_leading(rest.substr(1), " \t");
    if (rest.empty()) return malformed();
  }
  return out;
}

// RFC 3230 4.3.2, a list of algorithm=value, its empty elements ignored (RFC 9110 5.6.1.2).
AskedDigest read_old_digest(const std::vector<std::string_view>& lines) {
  const auto field = combined(lines);
  if (!field) return refuse("Digest is too long");
  AskedDigest out;
  std::string_view rest = *field;
  while (!rest.empty()) {
    const std::size_t end = std::min(rest.find(','), rest.size());
    const std::string_view element = without_trailing(without_leading(rest.substr(0, end), " \t"), " \t");
    rest.remove_prefix(std::min(end + 1, rest.size()));
    if (element.empty()) continue;
    const std::size_t equals = element.find('=');
    const std::string_view name = element.substr(0, equals);
    const std::string_view value = equals == std::string_view::npos ? std::string_view() : element.substr(equals + 1);
    if (name.empty() || value.empty() || !std::all_of(name.begin(), name.end(), token_char))
      return refuse("Digest is not a list of algorithm=value (RFC 3230)");
    if (!std::equal(name.begin(), name.end(), sha256_name.begin(), sha256_name.end(), [](char a, char b) { return lowered(a) == b; })) continue;
    const auto bytes = decoded(value);
    const auto hash = bytes ? hash_of(*bytes) : std::nullopt;
    if (!hash) return refuse("Digest: SHA-256 is not 32 bytes in base64");
    if (out.sha256 && *out.sha256 != *hash) return refuse("Digest gives two values for SHA-256");
    out.sha256 = hash;
  }
  return out;
}

}  // namespace

AskedDigest read_digest(const std::vector<std::string_view>& content_digest, const std::vector<std::string_view>& digest) {
  AskedDigest now = read_content_digest(content_digest);
  if (!now.refused.empty()) return now;
  AskedDigest old = read_old_digest(digest);
  if (!old.refused.empty() || !now.sha256) return old;
  if (old.sha256 && *old.sha256 != *now.sha256) return refuse("Content-Digest and Digest give different values for SHA-256");
  return now;
}

}  // namespace aonbharr::serve
