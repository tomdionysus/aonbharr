//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What a listing is asked for (the note TODO/2026-12-07-namespace-and-entries.md, "The listing"): the
// directory it lists under, and the place a page before it left off. Both come in the query of a
// request, its names and values decoded: untrusted bytes, refused when not understood. Pure code, no
// ports; every function waits on nothing and is thread-safe.

#include <map>
#include <optional>
#include <stdexcept>
#include <string>

namespace aonbharr::serve {

// A query refused: the message names the parameter and says why, never its value.
class BadQuery : public std::invalid_argument {
 public:
  using std::invalid_argument::invalid_argument;
};

struct ListingQuery {
  std::string under = "/";           // a directory's path in normal form, ending in `/`
  std::optional<std::string> after;  // a path in normal form that begins with `under`

  bool operator==(const ListingQuery&) const = default;
};

// Throws BadQuery for a name but `under` and `after`, a name twice, an `under` that is no
// directory's path, and an `after` listing_cursor() would not give for a path beneath it.
ListingQuery read_listing_query(const std::multimap<std::string, std::string>& query);

// The `after` that goes on from `path`: opaque to a client.
std::string listing_cursor(const std::string& path);

}  // namespace aonbharr::serve
