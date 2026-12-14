//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// An upload's Cache-Control. Nothing may escape the reader, a refusal can stand in an answer, and what
// it takes is a policy that its own field gives again.

#include <algorithm>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/serve/cache_control.h"
#include "aonbharr/serve/field_text.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::serve;

void check(std::span<const uint8_t> data) {
  const std::string text(data.begin(), data.end());
  const auto got = read_cache_control({text}, header_line_default_bytes);
  if (!std::all_of(got.refused.begin(), got.refused.end(), [](char c) { return c >= ' ' && c <= '~'; }))
    throw std::logic_error("cache control: a refusal that cannot be shown");
  if (!got.policy) return;
  if (!got.refused.empty()) throw std::logic_error("cache control: taken and refused");
  if (got.policy->inherit) throw std::logic_error("cache control: a field that inherits");
  if (read_cache_control({cache_control(*got.policy)}, header_line_default_bytes) != got)
    throw std::logic_error("cache control: a policy its own field does not give");
}

std::vector<dannan::net::Bytes> seeds() {
  std::vector<dannan::net::Bytes> out;
  for (const std::string_view field : {"max-age=31536000, immutable", "No-Cache,no-store", "max-age=\"60\"", "public", "no-cache=\"a, b\"", " , "})
    out.emplace_back(field.begin(), field.end());
  return out;
}

const dannan::fuzz::Registration registration("cache_control", check, seeds);

}  // namespace
