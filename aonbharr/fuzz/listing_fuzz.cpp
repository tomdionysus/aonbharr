//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A listing's query, `under` and `after` split at the first NUL, through its parser. Only BadQuery may
// escape it; whatever it accepts names a directory in normal form and a place beneath it, and has one
// cursor.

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

void check(std::span<const uint8_t> data) {
  const auto split = std::find(data.begin(), data.end(), uint8_t{0});
  std::multimap<std::string, std::string> query{{"under", std::string(data.begin(), split)}};
  if (split != data.end()) query.emplace("after", std::string(split + 1, data.end()));
  ListingQuery out;
  try {
    out = read_listing_query(query);
  } catch (const BadQuery&) {
    return;
  }
  if (out.under.empty() || out.under.back() != '/') fail("not a directory");
  if (aonbharr::names::normalise_path(out.under) != out.under) fail("a directory out of normal form");
  if (out.after.has_value() != query.contains("after")) fail("a cursor lost or made up");
  if (!out.after) return;
  if (!out.after->starts_with(out.under)) fail("a place outside the listing");
  if (listing_cursor(*out.after) != query.find("after")->second) fail("two cursors for one place");
}

std::vector<dannan::net::Bytes> seeds() {
  using namespace std::string_view_literals;
  std::vector<dannan::net::Bytes> out;
  // The cursors are of /a/1, /docs/x and /b.
  for (const std::string_view text : {"/"sv, "/docs/"sv, "/a/\0L2EvMQ"sv, "/docs/\0L2RvY3MveA"sv, "/\0L2I"sv, "/caf%c3%a9/"sv, "/a/../b/"sv})
    out.emplace_back(text.begin(), text.end());
  return out;
}

const dannan::fuzz::Registration registration("listing", check, seeds);

}  // namespace
