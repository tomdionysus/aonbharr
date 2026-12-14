//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A request's Content-Digest and Digest, each made of the input's lines. Nothing may escape the
// reader, a refusal gives no digest, and a digest read is the one read back from its own canonical
// form in both fields.

#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/serve/digest.h"
#include "aonbharr/serve/field_text.h"
#include "dannan/encoding/base.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::serve;

void check_one(const AskedDigest& asked) {
  if (!asked.sha256) return;
  if (!asked.refused.empty()) throw std::logic_error("digest: refused, with a digest");
  const std::string base64 = dannan::encoding::base64(asked.sha256->bytes);
  const std::string content = "sha-256=:" + base64 + ":";
  const std::string old = "sha-256=" + base64;
  if (read_digest({content}, {old}, header_line_default_bytes) != asked) throw std::logic_error("digest: its canonical form is read as another");
}

void check(std::span<const uint8_t> data) {
  std::string_view text(reinterpret_cast<const char*>(data.data()), data.size());
  std::vector<std::string_view> lines;
  while (true) {
    const std::size_t end = text.find('\n');
    lines.push_back(text.substr(0, end));
    if (end == std::string_view::npos) break;
    text.remove_prefix(end + 1);
  }
  check_one(read_digest(lines, {}, header_line_default_bytes));
  check_one(read_digest({}, lines, header_line_default_bytes));
  check_one(read_digest(lines, lines, header_line_default_bytes));
}

std::vector<dannan::net::Bytes> seeds() {
  std::vector<dannan::net::Bytes> out;
  for (const std::string field :
       {"sha-256=:RK/0qy18MlBSVnWgjwz6lZEWjP/lF5HF9bvEF8FabDg=:", "sha-512=:AAAA:\nsha-256=:47DEQpj8HBSa+/TImW+5JCeuQeRkm5NMpJWZG3hSuFU=:",
        "MD5=HUXZLQLMuI/KZ5KDcJPcOA==, SHA-256=RK/0qy18MlBSVnWgjwz6lZEWjP/lF5HF9bvEF8FabDg=", "sha-256;a=1", "a=(1 2);b, c"})
    out.emplace_back(field.begin(), field.end());
  return out;
}

const dannan::fuzz::Registration registration("digest", check, seeds);

}  // namespace
