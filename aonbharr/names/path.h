//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// A request's path in the one normal form that is a key of a tenant's path space
// (TODO/2026-12-07-namespace-and-entries.md), so that one resource is one key and two keys are
// never one resource. The input is the path of an origin-form request target, the query already
// split off: untrusted bytes, bounded before any work and refused when not understood. Pure code,
// no ports.
//
// The normal form is RFC 3986's, made strict. Every escape has upper-case hex (6.2.2.1). An escape
// of a character that may stand in a segment as itself is decoded (6.2.2.2 for the unreserved
// characters; the sub-delimiters, `:` and `@` too, as file servers treat them). `/`, `%`, a space,
// any other character a path may not carry and every non-ASCII byte stay escaped. Dot-segments are
// then removed (5.2.4), escaped dots included. Case is kept.

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

#include "dagda/heads/tree.h"

namespace aonbharr::names {

// The longest normal form: Dagda's tree key bound, the namespace's key being the path, so it follows
// when Dagda lifts it. What a request may send is the operator's header line (serve::read_target).
inline constexpr std::size_t path_max_bytes = dagda::heads::TreeLimits{}.key_max_bytes;

// A path refused: the message says why, never the bytes themselves.
class BadPath : public std::invalid_argument {
 public:
  using std::invalid_argument::invalid_argument;
};

// `path` in normal form. Throws BadPath for: no leading `/`; an input over three times
// path_max_bytes, or a normal form over path_max_bytes; a malformed escape; a control byte, raw or
// escaped; a raw character a path may not carry (a space, `"`, `<`, `?`, `#`, `\`, non-ASCII...);
// an empty segment; a `..` above the root. Waits on nothing; thread-safe.
std::string normalise_path(std::string_view path);

}  // namespace aonbharr::names
