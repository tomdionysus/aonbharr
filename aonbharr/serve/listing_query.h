//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What a listing of one directory of a tenant's paths is asked for, in the common shape of every
// service's lists (../tir-admin/docs/admin-api.md, "Lists"): the directory (`under`), the page
// (`cursor`, `limit`), the order (`sort`) and what it keeps (`filter[f]`, `filter[f][op]`, `q`).
// They come in the query of a request, its names and values decoded: untrusted bytes, refused when
// not understood. Pure code, no ports; every function waits on nothing and is thread-safe.
//
// The listing is in the order of the paths' bytes, which is the store's. Another order, by any
// field or by path descending, waits on Dagda reading a space in it (G10, TODO/2026-12-06-requests.md)
// and is refused, naming that, until then: never sorted a page at a time.
//
// A cursor is opaque to a client: it carries the directory, the filters and the search it was read
// under, and is refused with others, and the last place a page reached.

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "dannan/json/json.h"

namespace aonbharr::serve {

// A query refused: the message names the parameter and says why, never its value.
class BadQuery : public std::invalid_argument {
 public:
  using std::invalid_argument::invalid_argument;
};

enum class Compare : uint8_t { equal, gt, gte, lt, lte };

// `filter[field]=a,b` keeps an item whose field is one of the values; `filter[field][gt]=n` one whose
// number is past n. A field the item does not have passes no filter on it.
struct ListFilter {
  std::string field;
  Compare compare = Compare::equal;
  std::vector<std::string> values;  // one for a comparison

  bool operator==(const ListFilter&) const = default;
};

struct ListingBounds {
  size_t limit_default = 100;
  size_t limit_max = 1000;  // a limit above it is cut to it
};

struct ListingQuery {
  std::string under = "/";  // a directory's path in normal form, ending in `/`
  // From the cursor: the last place a page before reached, a path in normal form beneath `under`.
  // One ending in `/` is a directory, and stands for everything beneath it.
  std::optional<std::string> after;
  size_t limit = 0;
  std::vector<ListFilter> filters;  // in the order of their parameters' names
  std::optional<std::string> text;  // `q`, in lower case

  bool operator==(const ListingQuery&) const = default;
};

// Throws BadQuery for a name it does not know, a name twice, an `under` that is no directory's path,
// a limit that is not a whole number from 1, a sort on anything but `path` ascending, a filter on a
// field the items do not have or by a comparison its kind does not take or with a value of another
// kind, and a cursor listing_cursor() did not give for this directory, these filters and this search.
ListingQuery read_listing_query(const std::multimap<std::string, std::string>& query, ListingBounds bounds = {});

// The cursor that goes on from `place` under what `asked` asks for.
std::string listing_cursor(const ListingQuery& asked, const std::string& place);

// Whether an item, as the listing answers it, passes the query's filters and its search: `q` is
// found, case ignored, in one of the item's text fields.
bool keeps(const ListingQuery& asked, const dannan::json::object& item);

}  // namespace aonbharr::serve
