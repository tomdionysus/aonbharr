//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/cache_control.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <utility>

#include "aonbharr/serve/field_text.h"

namespace aonbharr::serve {
namespace {

AskedCache refuse(std::string why) { return {std::nullopt, "Cache-Control: " + std::move(why)}; }

// Delta-seconds (RFC 9111 1.2.2), as a token or quoted (5.2); nothing past what a policy holds.
std::optional<uint32_t> seconds(std::string_view text) {
  if (text.size() > 2 && text.front() == '"' && text.back() == '"') text = text.substr(1, text.size() - 2);
  if (text.empty() || !std::all_of(text.begin(), text.end(), digit)) return std::nullopt;
  uint32_t out = 0;
  if (std::from_chars(text.data(), text.data() + text.size(), out).ec != std::errc{}) return std::nullopt;
  return out;
}

}  // namespace

AskedCache read_cache_control(const std::vector<std::string_view>& lines, std::size_t max_bytes) {
  const auto field = combined(lines, max_bytes);
  if (!field) return refuse("it is too long");
  names::CachePolicy policy;
  bool any = false;
  std::string_view rest = *field;
  while (!rest.empty()) {
    const std::string_view element = take_element(rest);
    if (element.empty()) continue;
    const std::size_t equals = element.find('=');
    if (!is_token(element.substr(0, equals))) return refuse("it is not a list of directives (RFC 9111 5.2)");
    std::string name(element.substr(0, equals));
    std::transform(name.begin(), name.end(), name.begin(), lowered);
    const bool valued = equals != std::string_view::npos;

    bool again = false;
    if (name == "max-age") {
      again = policy.max_age.has_value();
      policy.max_age = valued ? seconds(element.substr(equals + 1)) : std::nullopt;
      if (!policy.max_age) return refuse("max-age is not a number of seconds that is kept here");
    } else {
      bool* const flag = name == "no-store" ? &policy.no_store : name == "no-cache" ? &policy.no_cache : name == "immutable" ? &policy.immutable : nullptr;
      if (flag == nullptr) return refuse(name + " is not kept here; no-store, no-cache, immutable and max-age are");
      if (valued) return refuse(name + " is kept here without a value only");
      again = std::exchange(*flag, true);
    }
    if (again) return refuse(name + " is given twice");
    any = true;
  }
  if (!any) return {};
  return {policy, {}};
}

std::string cache_control(const names::CachePolicy& policy) {
  std::string out;
  const auto add = [&out](const std::string& directive) { out += (out.empty() ? "" : ", ") + directive; };
  if (policy.no_store) add("no-store");
  if (policy.no_cache) add("no-cache");
  if (policy.immutable) add("immutable");
  if (policy.max_age) add("max-age=" + std::to_string(*policy.max_age));
  return out;
}

}  // namespace aonbharr::serve
