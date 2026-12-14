//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A listing's query through its parser: the input split at NULs into `under`, `cursor`, and then
// pairs of a name and a value. Only BadQuery may escape it; whatever it accepts names a directory in
// normal form, a limit within its bounds, filters with their values, and a place beneath the
// directory that has one cursor.

#include <algorithm>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/path.h"
#include "aonbharr/serve/listing_query.h"
#include "dannan/fuzz/fuzz.h"

namespace {

using namespace aonbharr::serve;

void fail(const char* what) { throw std::logic_error(std::string("listing: ") + what); }

std::vector<std::string> split(std::span<const uint8_t> data) {
  std::vector<std::string> out;
  auto from = data.begin();
  while (true) {
    const auto at = std::find(from, data.end(), uint8_t{0});
    out.emplace_back(from, at);
    if (at == data.end()) return out;
    from = at + 1;
  }
}

void check(std::span<const uint8_t> data) {
  const auto parts = split(data);
  std::multimap<std::string, std::string> query{{"under", parts[0]}};
  if (parts.size() > 1 && !parts[1].empty()) query.emplace("cursor", parts[1]);
  for (size_t at = 2; at + 1 < parts.size(); at += 2) query.emplace(parts[at], parts[at + 1]);
  const ListingBounds bounds{.limit_default = 100, .limit_max = 1000};
  ListingQuery out;
  try {
    out = read_listing_query(query, bounds);
  } catch (const BadQuery&) {
    return;
  }
  if (out.under.empty() || out.under.back() != '/') fail("not a directory");
  if (aonbharr::names::normalise_path(out.under) != out.under) fail("a directory out of normal form");
  if (out.limit < 1 || out.limit > bounds.limit_max) fail("a limit out of its bounds");
  for (const auto& filter : out.filters)
    if (filter.values.empty() || (filter.compare != Compare::equal && filter.values.size() != 1)) fail("a filter without its values");
  if (out.after.has_value() != query.contains("cursor")) fail("a cursor lost or made up");
  if (!out.after) return;
  if (!out.after->starts_with(out.under) || out.after->size() == out.under.size()) fail("a place outside the listing");
  if (listing_cursor(out, *out.after) != query.find("cursor")->second) fail("two cursors for one place");
}

std::string joined(const std::vector<std::string>& parts) {
  std::string out;
  for (size_t at = 0; at < parts.size(); ++at) {
    if (at > 0) out.push_back('\0');
    out += parts[at];
  }
  return out;
}

std::vector<dannan::net::Bytes> seeds() {
  ListingQuery under_a;
  under_a.under = "/a/";
  const std::vector<std::string> texts{
      "/",
      "/docs/",
      joined({"/a/", listing_cursor(under_a, "/a/1")}),
      joined({"/", listing_cursor(ListingQuery{}, "/b/")}),
      "/caf%c3%a9/",
      "/a/../b/",
      joined({"/", "", "limit", "50", "sort", "path", "q", "read", "filter[length][gt]", "10", "filter[access]", "everyone,authorised"}),
  };
  std::vector<dannan::net::Bytes> out;
  for (const auto& text : texts) out.emplace_back(text.begin(), text.end());
  return out;
}

const dannan::fuzz::Registration registration("listing", check, seeds);

}  // namespace
