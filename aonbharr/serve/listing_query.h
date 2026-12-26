//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What a list of the admin API is asked for, in the common shape of every service's lists
// (../tir-admin/docs/admin-api.md, "Lists"): the page (`cursor`, `limit`), the order (`sort`) and
// what it keeps (`filter[f]`, `filter[f][op]`, `q`), and for a tenant's paths the directory
// (`under`). They come in the query of a request, its names and values decoded: untrusted bytes,
// refused when not understood. Pure code, no ports; every function waits on nothing and is
// thread-safe.
//
// A list's shape says what its items hold: their key, the fields it sorts and filters on and their
// kinds, and the fields `q` searches. The paths' listing is one directory in the order of the paths'
// bytes, which is the store's: another order, by any field or by path descending, waits on Dagda
// reading a space in it (G10, TODO/2026-12-06-requests.md) and is refused, naming that, until then;
// never sorted a page at a time. The tenants are held whole, so their list is sorted whole, on every
// field it has, either way, the key breaking the last tie, a state in the order of its values and a
// null after every value.
//
// A cursor is opaque to a client: it carries the directory, the filters, the search and the order it
// was read under, and is refused with others, and the last place a page reached: a path, or a sorted
// list's last item's sort values and key.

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

// A field of a list's items that the list sorts and filters on.
struct ListField {
  enum class Kind : uint8_t { text, number, state };
  std::string name;
  Kind kind = Kind::text;
  std::vector<std::string> states;  // a state's values, in the order it sorts
};

struct ListShape {
  std::string key;                       // the item's identity: unique, a string, breaking the last tie
  std::vector<ListField> fields;         // what it sorts and filters on, the key among them
  std::vector<std::string> text_fields;  // what `q` searches: strings, or arrays of them
  bool directory = false;                // takes `under`, in the order of its key alone (G10)
};

// The paths of one directory of a tenant (openapi.json, PathItem).
ListShape path_list();
// The tenants (openapi.json, Tenant).
ListShape tenant_list();
// The tenants known by an identity, their names a setting (serve/tenant_api.h).
ListShape named_tenant_list();

struct SortKey {
  std::string field;
  bool descending = false;

  bool operator==(const SortKey&) const = default;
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
  // From the cursor of a list sorted whole: the last item's sort values, then its key.
  std::optional<dannan::json::array> after_item;
  size_t limit = 0;
  std::vector<SortKey> sort;        // empty: by the key ascending
  std::vector<ListFilter> filters;  // in the order of their parameters' names
  std::optional<std::string> text;  // `q`, in lower case

  bool operator==(const ListingQuery&) const = default;
};

// Throws BadQuery for a name it does not know, a name twice, an `under` that is no directory's path
// or given to a list that is no directory, a limit that is not a whole number from 1, a sort on a
// field the shape lacks or names twice (and on anything but the key ascending, for a directory), a
// filter on a field the shape lacks or by a comparison its kind does not take or with a value of
// another kind, and a cursor that list_cursor() or listing_cursor() did not give for this list, these
// filters, this search and this order.
ListingQuery read_list_query(const std::multimap<std::string, std::string>& query, const ListShape& shape, ListingBounds bounds = {});
// The paths' listing: read_list_query() with path_list().
ListingQuery read_listing_query(const std::multimap<std::string, std::string>& query, ListingBounds bounds = {});

// The cursor of the paths' listing that goes on from `place` under what `asked` asks for.
std::string listing_cursor(const ListingQuery& asked, const std::string& place);
// The cursor of a list sorted whole that goes on after `item`, as the list answers it.
std::string list_cursor(const ListingQuery& asked, const ListShape& shape, const dannan::json::object& item);

// Whether `a` comes before `b` in the order asked for: a strict weak order, total over items with
// distinct keys.
bool comes_before(const ListingQuery& asked, const ListShape& shape, const dannan::json::object& a, const dannan::json::object& b);
// Whether `item` comes after the place the query's cursor reached; with no cursor, every item does.
bool past_cursor(const ListingQuery& asked, const ListShape& shape, const dannan::json::object& item);

// Whether an item, as the list answers it, passes the query's filters and its search: `q` is found,
// case ignored, in one of the shape's text fields.
bool keeps(const ListingQuery& asked, const ListShape& shape, const dannan::json::object& item);
// keeps() for the paths' listing.
bool keeps(const ListingQuery& asked, const dannan::json::object& item);

// The page of a list held whole: those of `items` the query keeps, in its order, past its cursor.
dannan::json::object whole_page(const ListingQuery& query, const ListShape& shape, std::vector<dannan::json::object> items);

}  // namespace aonbharr::serve
