//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/listing_query.h"

#include <algorithm>
#include <cmath>
#include <span>
#include <string_view>

#include "aonbharr/names/path.h"
#include "dannan/encoding/base.h"

namespace aonbharr::serve {

namespace {

namespace json = dannan::json;

enum class Kind : uint8_t { text, number, access };

// The fields of an item of the listing (aonbharr/admin/openapi.json, PathItem) that it filters on.
std::optional<Kind> kind_of(std::string_view field) {
  if (field == "length" || field == "modified") return Kind::number;
  if (field == "access") return Kind::access;
  if (field == "path" || field == "sha256" || field == "media_type" || field == "principal" || field == "unreadable") return Kind::text;
  return std::nullopt;
}

inline constexpr std::string_view text_fields[] = {"path", "sha256", "media_type", "access", "principal", "unreadable"};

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
ListFilter read_filter(const std::string& name, const std::string& value) {
  const std::string_view rest = std::string_view(name).substr(std::string_view("filter[").size());
  const auto close = rest.find(']');
  if (close == std::string_view::npos || close == 0) throw BadQuery("a filter's name is filter[field] or filter[field][op]");
  ListFilter out;
  out.field = std::string(rest.substr(0, close));
  const auto kind = kind_of(out.field);
  if (!kind) throw BadQuery("filter: the items have no such field");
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
    if (*kind == Kind::access && each != "everyone" && each != "authorised") throw BadQuery("filter[access]: everyone or authorised");
  }
  return out;
}

void read_sort(const std::string& value) {
  if (value == "path") return;
  for (const auto& each : split_values(value)) {
    const std::string_view field = std::string_view(each).substr(each.starts_with('-') ? 1 : 0);
    if (!kind_of(field)) throw BadQuery("sort: the items have no such field");
  }
  throw BadQuery("sort: the listing is in the order of its paths until the store reads a directory in another (Dagda, G10)");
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

// What a cursor is read under: everything but its place, the page's size and the order (which is
// one). The array's compact text is the cursor's one spelling.
json::array read_under(const ListingQuery& asked) {
  json::array filters;
  for (const auto& filter : asked.filters) {
    json::array values;
    for (const auto& each : filter.values) values.emplace_back(each);
    filters.emplace_back(json::array{json::value(filter.field), json::value(name_of(filter.compare)), std::move(values)});
  }
  json::array out{1, json::value(asked.under), std::move(filters)};
  out.emplace_back(asked.text ? json::value(*asked.text) : json::value(nullptr));
  return out;
}

inline constexpr size_t cursor_max_chars = 64 * 1024;

std::string read_cursor(const std::string& text, const ListingQuery& asked) {
  const auto refused = [] { return BadQuery("cursor: not one this listing gave"); };
  if (text.empty() || text.size() > cursor_max_chars) throw refused();
  const auto bytes = dannan::encoding::base64url_decode(text, dannan::encoding::Padding::none, dannan::encoding::Strictness::canonical);
  if (!bytes) throw refused();
  const auto parsed = json::parse(std::span<const uint8_t>(*bytes));
  if (!parsed || !parsed->is_array() || json::to_bytes(*parsed) != *bytes) throw refused();
  auto held = parsed->as_array();
  if (held.size() != 5 || !held.back().is_string()) throw refused();
  std::string place(held.back().as_string());
  held.pop_back();
  if (held != read_under(asked)) throw BadQuery("cursor: given with another directory, filter or search than it was read under");
  bool normal = false;
  try {
    normal = names::normalise_path(place) == place;
  } catch (const names::BadPath&) {
  }
  if (!normal || !place.starts_with(asked.under) || place.size() == asked.under.size()) throw refused();
  return place;
}

std::string lower(std::string_view text) {
  std::string out(text);
  for (auto& c : out)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return out;
}

bool passes(const ListFilter& filter, const json::value& held) {
  if (held.is_string()) return std::find(filter.values.begin(), filter.values.end(), std::string_view(held.as_string())) != filter.values.end();
  if (!held.is_number()) return false;
  const auto number = held.is_int64()    ? static_cast<long double>(held.as_int64())
                      : held.is_uint64() ? static_cast<long double>(held.as_uint64())
                                         : held.as_double();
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

}  // namespace

ListingQuery read_listing_query(const std::multimap<std::string, std::string>& query, ListingBounds bounds) {
  ListingQuery out;
  out.limit = std::min(bounds.limit_default, bounds.limit_max);
  const std::string* cursor = nullptr;
  for (auto at = query.begin(); at != query.end(); ++at) {
    const auto& [name, value] = *at;
    if (const auto next = std::next(at); next != query.end() && next->first == name) {
      const bool known = name == "under" || name == "cursor" || name == "limit" || name == "sort" || name == "q" || name.starts_with("filter[");
      throw BadQuery(known ? name.substr(0, name.find(']') + 1) + ": given more than once" : "a parameter given more than once");
    }
    if (name == "under") {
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
      read_sort(value);
    } else if (name == "q") {
      out.text = lower(value);
    } else if (name.starts_with("filter[")) {
      out.filters.push_back(read_filter(name, value));
    } else {
      throw BadQuery("a listing takes under, cursor, limit, sort, filter and q");
    }
  }
  if (cursor) out.after = read_cursor(*cursor, out);
  return out;
}

std::string listing_cursor(const ListingQuery& asked, const std::string& place) {
  auto held = read_under(asked);
  held.emplace_back(place);
  const auto bytes = json::to_bytes(held);
  return dannan::encoding::base64url(std::span<const uint8_t>(bytes));
}

bool keeps(const ListingQuery& asked, const json::object& item) {
  for (const auto& filter : asked.filters) {
    const auto* held = item.if_contains(filter.field);
    if (!held || held->is_null() || !passes(filter, *held)) return false;
  }
  if (!asked.text) return true;
  return std::any_of(std::begin(text_fields), std::end(text_fields), [&](std::string_view field) {
    const auto* held = item.if_contains(field);
    return held && held->is_string() && lower(held->as_string()).find(*asked.text) != std::string::npos;
  });
}

}  // namespace aonbharr::serve
