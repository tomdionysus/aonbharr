//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A request's Authorization, made of the input's lines, against a tenant whose one key is known.
// Nothing may escape the reader, a key is named only when it is the tenant's, and only its one
// spelling opens it.

#include <array>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/serve/upload_key.h"
#include "dannan/encoding/base.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::serve;

constexpr std::array<uint8_t, upload_secret_bytes> secret{7, 7, 7};

std::string good_token() { return "ci." + dannan::encoding::base64url(secret); }

void check(std::span<const uint8_t> data) {
  std::string_view text(reinterpret_cast<const char*>(data.data()), data.size());
  std::vector<std::string_view> lines;
  while (true) {
    const std::size_t end = text.find('\n');
    lines.push_back(text.substr(0, end));
    if (end == std::string_view::npos) break;
    text.remove_prefix(end + 1);
  }
  aonbharr::names::Tenant tenant;
  tenant.upload_keys = {{"ci", upload_key_verifier("site", "ci", dannan::identity::Secret(std::span<const uint8_t>(secret))), "/a"}};
  const KeyCheck covered = check_upload_key(lines, "site", tenant, "/a/b");
  const KeyCheck beside = check_upload_key(lines, "site", tenant, "/ab");
  const bool opened = covered.end == KeyEnd::granted;
  if (opened != (beside.end == KeyEnd::out_of_scope) || beside.end == KeyEnd::granted) throw std::logic_error("authorization: the scope is not what decided");
  if (opened != (covered.key == "ci") || (!opened && !covered.key.empty())) throw std::logic_error("authorization: a key named that did not open");
  if (opened && (lines.size() != 1 || !lines.front().ends_with(" " + good_token()))) throw std::logic_error("authorization: opened by another spelling");
  if (!opened) refusal(covered.end);
}

std::vector<dannan::net::Bytes> seeds() {
  std::vector<dannan::net::Bytes> out;
  for (const std::string& field : {"Bearer " + good_token(), "bearer   " + good_token(), "Bearer " + good_token() + "\nBasic YTpi", std::string("Basic YTpi"),
                                   std::string("Bearer a.b.c=="), std::string("Bearer")})
    out.emplace_back(field.begin(), field.end());
  return out;
}

const dannan::fuzz::Registration registration("authorization", check, seeds);

}  // namespace
