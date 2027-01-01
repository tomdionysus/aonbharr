//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/listing_query.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <string_view>
#include <utility>

#include "aonbharr/names/path.h"
#include "dannan/encoding/base.h"

namespace aonbharr::serve {

namespace {

namespace json = dannan::json;

using Kind = ListField::Kind;

const ListField* field_of(const ListShape& shape, std::string_view name) {
  const auto found = std::find_if(shape.fields.begin(), shape.fields.end(), [&](const ListField& field) { return field.name == name; });
  return found == shape.fields.end() ? nullptr : &*found;
}

// A number as a filter takes it: an optional minus, digits, and an optional fraction.
std::optional<long double> number_of(std::string_view text) {
  std::size_t at = 0;
  if (at < text.size() && text[at] == '-') ++at;
  const auto digits = [&] {
    const auto from = at;
    while (at < text.size() && text[at] >= '0' && text[at] <= '9') ++at;
    return at > from;
  };
  if (!digits()) return std::nullopt;
  if (at < text.size() && text[at] == '.') {
    ++at;
    if (!digits()) return std::nullopt;
  }
  if (at != text.size()) return std::nullopt;
  return std::strtold(std::string(text).c_str(), nullptr);
}

std::vector<std::string> split_values(const std::string& text) {
  std::vector<std::string> out;
  std::size_t from = 0;
  while (true) {
    const auto comma = text.find(',', from);
    out.push_back(text.substr(from, comma == std::string::npos ? std::string::npos : comma - from));
    if (comma == std::string::npos) return out;
    from = comma + 1;
  }
}

std::optional<Compare> compare_of(std::string_view name) {
  if (name == "gt") return Compare::gt;
  if (name == "gte") return Compare::gte;
  if (name == "lt") return Compare::lt;
  if (name == "lte") return Compare::lte;
  return std::nullopt;
}

std::string_view name_of(Compare compare) {
  switch (compare) {
    case Compare::gt:
      return "gt";
    case Compare::gte:
      return "gte";
    case Compare::lt:
      return "lt";
    case Compare::lte:
      return "lte";
    case Compare::equal:
      break;
  }
  return "eq";
}

// `filter[field]` or `filter[field][op]`, its value checked against the field's kind.
ListFilter read_filter(const std::string& name, const std::string& value, const ListShape& shape) {
  const std::string_view rest = std::string_view(name).substr(std::string_view("filter[").size());
  const auto close = rest.find(']');
  if (close == std::string_view::npos || close == 0) throw BadQuery("a filter's name is filter[field] or filter[field][op]");
  ListFilter out;
  out.field = std::string(rest.substr(0, close));
  const auto* field = field_of(shape, out.field);
  if (!field) throw BadQuery("filter: the items have no such field");
  const auto kind = &field->kind;
  const auto after = rest.substr(close + 1);
  if (!after.empty()) {
    if (after.size() < 3 || after.front() != '[' || after.back() != ']') throw BadQuery("a filter's name is filter[field] or filter[field][op]");
    const auto compare = compare_of(after.substr(1, after.size() - 2));
    if (!compare) throw BadQuery("filter[" + out.field + "]: a comparison is gt, gte, lt or lte");
    if (*kind != Kind::number) throw BadQuery("filter[" + out.field + "]: only a number is compared");
    out.compare = *compare;
  }
  out.values = split_values(value);
  if (out.compare != Compare::equal && out.values.size() != 1) throw BadQuery("filter[" + out.field + "]: a comparison takes one number");
  for (const auto& each : out.values) {
    if (each.empty()) throw BadQuery("filter[" + out.field + "]: an empty value");
    if (*kind == Kind::number && !number_of(each)) throw BadQuery("filter[" + out.field + "]: not a number");
    if (*kind == Kind::state && std::find(field->states.begin(), field->states.end(), each) == field->states.end())
      throw BadQuery("filter[" + out.field + "]: not one of its values");
  }
  return out;
}

std::vector<SortKey> read_sort(const std::string& value, const ListShape& shape) {
  std::vector<SortKey> out;
  for (const auto& each : split_values(value)) {
    SortKey key{.field = each.substr(each.starts_with('-') ? 1 : 0), .descending = each.starts_with('-')};
    if (!field_of(shape, key.field)) throw BadQuery("sort: the items have no such field");
    if (std::any_of(out.begin(), out.end(), [&](const SortKey& seen) { return seen.field == key.field; })) throw BadQuery("sort: a field named twice");
    out.push_back(std::move(key));
  }
  if (shape.directory) {
    if (out == std::vector<SortKey>{{shape.key, false}}) return {};
    throw BadQuery("sort: the listing is in the order of its paths until the store reads a directory in another (Dagda, G10)");
  }
  return out;
}

size_t read_limit(const std::string& value, const ListingBounds& bounds) {
  if (value.empty() || value.front() < '1' || value.front() > '9' || !std::all_of(value.begin(), value.end(), [](char c) { return c >= '0' && c <= '9'; }))
    throw BadQuery("limit: a whole number from 1");
  size_t out = 0;
  for (const char c : value) {
    out = out * 10 + static_cast<size_t>(c - '0');
    if (out >= bounds.limit_max) return bounds.limit_max;
  }
  return out;
}

// What a cursor is read under: everything but its place and the page's size. A directory's order is
// one, so it carries none. The array's compact text is the cursor's one spelling.
json::array read_under(const ListingQuery& asked, const ListShape& shape) {
  json::array filters;
  for (const auto& filter : asked.filters) {
    json::array values;
    for (const auto& each : filter.values) values.emplace_back(each);
    filters.emplace_back(json::array{json::value(filter.field), json::value(name_of(filter.compare)), std::move(values)});
  }
  json::array out{1, shape.directory ? json::value(asked.under) : json::value(nullptr), std::move(filters)};
  out.emplace_back(asked.text ? json::value(*asked.text) : json::value(nullptr));
  if (!shape.directory) {
    json::array sort;
    for (const auto& key : asked.sort) sort.emplace_back((key.descending ? "-" : "") + key.field);
    out.emplace_back(std::move(sort));
  }
  return out;
}

std::string encode_cursor(json::array held) {
  const auto bytes = json::to_bytes(held);
  return dannan::encoding::base64url(std::span<const uint8_t>(bytes));
}

// A number held in an item, or none.
std::optional<long double> number_in(const json::value& held) {
  if (held.is_int64()) return static_cast<long double>(held.as_int64());
  if (held.is_uint64()) return static_cast<long double>(held.as_uint64());
  if (held.is_double()) return held.as_double();
  return std::nullopt;
}

// Whether a value is one a field of its kind may hold in a cursor's place.
bool fits(const ListField& field, const json::value& held) {
  if (held.is_null()) return true;
  switch (field.kind) {
    case Kind::number:
      return number_in(held).has_value();
    case Kind::state:
      return held.is_string() && std::find(field.states.begin(), field.states.end(), std::string_view(held.as_string())) != field.states.end();
    case Kind::text:
      return held.is_string();
  }
  return false;
}

inline constexpr size_t cursor_max_chars = 64 * 1024;

// Reads a cursor into the query's place, refusing one given for another list or under another
// directory, filter, search or order.
void read_cursor(const std::string& text, ListingQuery& asked, const ListShape& shape) {
  const auto refused = [] { return BadQuery("cursor: not one this list gave"); };
  if (text.empty() || text.size() > cursor_max_chars) throw refused();
  const auto bytes = dannan::encoding::base64url_decode(text, dannan::encoding::Padding::none, dannan::encoding::Strictness::canonical);
  if (!bytes) throw refused();
  const auto parsed = json::parse(std::span<const uint8_t>(*bytes));
  if (!parsed || !parsed->is_array() || json::to_bytes(*parsed) != *bytes) throw refused();
  auto held = parsed->as_array();
  const auto under = read_under(asked, shape);
  if (held.size() != under.size() + 1) throw refused();
  auto place = std::move(held.back());
  held.pop_back();
  if (held != under) throw BadQuery("cursor: given with another directory, filter, search or order than it was read under");
  if (shape.directory) {
    if (!place.is_string()) throw refused();
    std::string path(place.as_string());
    bool normal = false;
    try {
      normal = names::normalise_path(path) == path;
    } catch (const names::BadPath&) {
    }
    if (!normal || !path.starts_with(asked.under) || path.size() == asked.under.size()) throw refused();
    asked.after = std::move(path);
    return;
  }
  if (!place.is_array()) throw refused();
  const auto& values = place.as_array();
  if (values.size() != asked.sort.size() + 1 || !values.back().is_string()) throw refused();
  for (std::size_t at = 0; at < asked.sort.size(); ++at) {
    if (!fits(*field_of(shape, asked.sort[at].field), values[at])) throw refused();
    if (asked.sort[at].field == shape.key && values[at] != values.back()) throw refused();
  }
  asked.after_item = values;
}

std::string lower(std::string_view text) {
  std::string out(text);
  for (auto& c : out)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return out;
}

bool passes(const ListFilter& filter, const json::value& held) {
  if (held.is_string()) return std::find(filter.values.begin(), filter.values.end(), std::string_view(held.as_string())) != filter.values.end();
  const auto found = number_in(held);
  if (!found) return false;
  const auto number = *found;
  if (filter.compare == Compare::equal)
    return std::any_of(filter.values.begin(), filter.values.end(), [&](const std::string& each) { return *number_of(each) == number; });
  const auto bound = *number_of(filter.values.front());
  switch (filter.compare) {
    case Compare::gt:
      return number > bound;
    case Compare::gte:
      return number >= bound;
    case Compare::lt:
      return number < bound;
    case Compare::lte:
      return number <= bound;
    case Compare::equal:
      break;
  }
  return false;
}

bool found_in(const json::value& held, const std::string& text) {
  if (held.is_string()) return lower(held.as_string()).find(text) != std::string::npos;
  if (held.is_array()) return std::any_of(held.as_array().begin(), held.as_array().end(), [&](const json::value& each) { return found_in(each, text); });
  return false;
}

const json::value null_value;

const json::value& value_at(const json::object& item, std::string_view field) {
  const auto* held = item.if_contains(field);
  return held ? *held : null_value;
}

// Below, equal or above, as -1, 0 or 1, of two values of one field, ascending, a null after every
// value; a value its field cannot hold sorts as a null.
int order_of(const ListField& field, const json::value& a, const json::value& b) {
  const bool a_null = a.is_null() || !fits(field, a), b_null = b.is_null() || !fits(field, b);
  if (a_null || b_null) return a_null == b_null ? 0 : (a_null ? 1 : -1);
  const auto three = [](const auto& x, const auto& y) { return x < y ? -1 : (y < x ? 1 : 0); };
  switch (field.kind) {
    case Kind::number:
      return three(*number_in(a), *number_in(b));
    case Kind::state: {
      const auto rank = [&](const json::value& v) {
        return std::find(field.states.begin(), field.states.end(), std::string_view(v.as_string())) - field.states.begin();
      };
      return three(rank(a), rank(b));
    }
    case Kind::text:
      return three(std::string_view(a.as_string()), std::string_view(b.as_string()));
  }
  return 0;
}

int compare_items(const ListingQuery& asked, const ListShape& shape, const json::object& a, const json::object& b) {
  for (const auto& key : asked.sort) {
    const auto& field = *field_of(shape, key.field);
    const auto& x = value_at(a, key.field);
    const auto& y = value_at(b, key.field);
    auto order = order_of(field, x, y);
    const bool either_null = x.is_null() || y.is_null() || !fits(field, x) || !fits(field, y);
    if (key.descending && !either_null) order = -order;
    if (order != 0) return order;
  }
  return order_of(*field_of(shape, shape.key), value_at(a, shape.key), value_at(b, shape.key));
}

ListField text(std::string name) { return {.name = std::move(name), .kind = Kind::text, .states = {}}; }
ListField number(std::string name) { return {.name = std::move(name), .kind = Kind::number, .states = {}}; }
ListField state(std::string name, std::vector<std::string> states) { return {.name = std::move(name), .kind = Kind::state, .states = std::move(states)}; }

}  // namespace

ListShape path_list() {
  return {
      .key = "path",
      .fields = {text("path"), number("length"), number("modified"), text("media_type"), text("sha256"), state("access", {"everyone", "authorised"}),
                 text("principal"), text("unreadable")},
      .text_fields = {"path", "sha256", "media_type", "access", "principal", "unreadable"},
      .directory = true,
  };
}

ListShape tenant_list() {
  return {
      .key = "id",
      .fields = {text("id"), state("durability", {"persisted", "replicated", "durable"}), number("entries_max"), number("upload_max"), text("cache"),
                 text("index"), text("fallback")},
      .text_fields = {"id", "hosts", "cache", "index", "fallback"},
      .directory = false,
  };
}

ListShape named_tenant_list() {
  auto out = tenant_list();
  for (const auto name : {"name", "unreadable"}) {
    out.fields.push_back(text(name));
    out.text_fields.push_back(name);
  }
  return out;
}

ListingQuery read_list_query(const std::multimap<std::string, std::string>& query, const ListShape& shape, ListingBounds bounds) {
  ListingQuery out;
  out.limit = std::min(bounds.limit_default, bounds.limit_max);
  const std::string* cursor = nullptr;
  for (auto at = query.begin(); at != query.end(); ++at) {
    const auto& [name, value] = *at;
    if (const auto next = std::next(at); next != query.end() && next->first == name) {
      const bool known = name == "under" || name == "cursor" || name == "limit" || name == "sort" || name == "q" || name.starts_with("filter[");
      throw BadQuery(known ? name.substr(0, name.find(']') + 1) + ": given more than once" : "a parameter given more than once");
    }
    if (name == "under" && shape.directory) {
      try {
        out.under = names::normalise_path(value);
      } catch (const names::BadPath& why) {
        throw BadQuery(std::string("under: ") + why.what());
      }
      if (out.under.back() != '/') throw BadQuery("under: a directory's path ends in a slash");
    } else if (name == "cursor") {
      cursor = &value;
    } else if (name == "limit") {
      out.limit = read_limit(value, bounds);
    } else if (name == "sort") {
      out.sort = read_sort(value, shape);
    } else if (name == "q") {
      out.text = lower(value);
    } else if (name.starts_with("filter[")) {
      out.filters.push_back(read_filter(name, value, shape));
    } else {
      throw BadQuery(shape.directory ? "a listing takes under, cursor, limit, sort, filter and q" : "a list takes cursor, limit, sort, filter and q");
    }
  }
  if (cursor) read_cursor(*cursor, out, shape);
  return out;
}

ListingQuery read_listing_query(const std::multimap<std::string, std::string>& query, ListingBounds bounds) {
  return read_list_query(query, path_list(), bounds);
}

std::string listing_cursor(const ListingQuery& asked, const std::string& place) {
  auto held = read_under(asked, path_list());
  held.emplace_back(place);
  return encode_cursor(std::move(held));
}

std::string list_cursor(const ListingQuery& asked, const ListShape& shape, const json::object& item) {
  json::array place;
  for (const auto& key : asked.sort) place.push_back(value_at(item, key.field));
  place.push_back(value_at(item, shape.key));
  auto held = read_under(asked, shape);
  held.emplace_back(std::move(place));
  return encode_cursor(std::move(held));
}

bool comes_before(const ListingQuery& asked, const ListShape& shape, const json::object& a, const json::object& b) {
  return compare_items(asked, shape, a, b) < 0;
}

bool past_cursor(const ListingQuery& asked, const ListShape& shape, const json::object& item) {
  if (!asked.after_item) return true;
  json::object reached;
  for (std::size_t at = 0; at < asked.sort.size(); ++at) reached[asked.sort[at].field] = asked.after_item->at(at);
  reached[shape.key] = asked.after_item->back();
  return compare_items(asked, shape, reached, item) < 0;
}

bool keeps(const ListingQuery& asked, const ListShape& shape, const json::object& item) {
  for (const auto& filter : asked.filters) {
    const auto* held = item.if_contains(filter.field);
    if (!held || held->is_null() || !passes(filter, *held)) return false;
  }
  if (!asked.text) return true;
  return std::any_of(shape.text_fields.begin(), shape.text_fields.end(), [&](const std::string& field) {
    const auto* held = item.if_contains(field);
    return held && found_in(*held, *asked.text);
  });
}

bool keeps(const ListingQuery& asked, const json::object& item) { return keeps(asked, path_list(), item); }

dannan::json::object whole_page(const ListingQuery& query, const ListShape& shape, std::vector<dannan::json::object> items) {
  std::erase_if(items, [&](const auto& item) { return !keeps(query, shape, item) || !past_cursor(query, shape, item); });
  const bool more = items.size() > query.limit;
  const auto shown = more ? query.limit : items.size();
  std::partial_sort(items.begin(), items.begin() + static_cast<std::ptrdiff_t>(shown), items.end(),
                    [&](const auto& a, const auto& b) { return comes_before(query, shape, a, b); });
  items.resize(shown);
  dannan::json::object out;
  out["next"] = more ? dannan::json::value(list_cursor(query, shape, items.back())) : dannan::json::value(nullptr);
  dannan::json::array page;
  for (auto& item : items) page.emplace_back(std::move(item));
  out["items"] = std::move(page);
  return out;
}

}  // namespace aonbharr::serve
