//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Cache-Control (RFC 9111 5.2), between its text and the policy an entry or a tenant holds: read from
// an upload's field lines or an operator's setting, and written on an answer. Pure code with no port.
//
// What is read is untrusted input: bounded, and refused whole where the RFC has a cache pass over
// what it does not know. The sender is storing a policy, not following one: a directive dropped in
// silence would be found missing only once browsers had cached without it.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/entry.h"

namespace aonbharr::serve {

// The lines of the field together, as RFC 9110 5.3 combines them: as long as nginx takes one
// request header line by default.
inline constexpr std::size_t cache_control_max_bytes = 8192;

// `refused` is empty unless the field is not one to be stored, then why, in words fit for an answer:
// of what was sent it repeats a directive's name at most, and only one that is a token.
struct AskedCache {
  std::optional<names::CachePolicy> policy;  // none: the field says nothing
  std::string refused;

  bool operator==(const AskedCache&) const = default;
};

// no-store, no-cache, immutable and max-age, each at most once, in any order and any case.
AskedCache read_cache_control(const std::vector<std::string_view>& lines);

// The field a policy asks for; empty: none. An inheriting policy asks for nothing itself.
std::string cache_control(const names::CachePolicy& policy);

}  // namespace aonbharr::serve
