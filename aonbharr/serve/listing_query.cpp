//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/listing_query.h"

#include <span>

#include "aonbharr/names/path.h"
#include "dannan/encoding/base.h"

namespace aonbharr::serve {

namespace {

// The path of a cursor, one spelling to each path.
std::string read_cursor(const std::string& text) {
  if (text.empty() || text.size() > (names::path_max_bytes * 8 + 5) / 6) throw BadQuery("after: not a cursor of this API");
  const auto bytes = dannan::encoding::base64url_decode(text, dannan::encoding::Padding::none, dannan::encoding::Strictness::canonical);
  if (!bytes) throw BadQuery("after: not a cursor of this API");
  return std::string(bytes->begin(), bytes->end());
}

}  // namespace

ListingQuery read_listing_query(const std::multimap<std::string, std::string>& query) {
  for (const auto& [name, value] : query) {
    if (name != "under" && name != "after") throw BadQuery("a listing takes only under and after");
    if (query.count(name) > 1) throw BadQuery(name + ": given more than once");
  }
  ListingQuery out;
  if (const auto found = query.find("under"); found != query.end()) {
    try {
      out.under = names::normalise_path(found->second);
    } catch (const names::BadPath& why) {
      throw BadQuery(std::string("under: ") + why.what());
    }
    if (out.under.back() != '/') throw BadQuery("under: a directory's path ends in a slash");
  }
  if (const auto found = query.find("after"); found != query.end()) {
    auto path = read_cursor(found->second);
    bool normal = false;
    try {
      normal = names::normalise_path(path) == path;
    } catch (const names::BadPath&) {
    }
    if (!normal || !path.starts_with(out.under)) throw BadQuery("after: not a cursor of this listing");
    out.after = std::move(path);
  }
  return out;
}

std::string listing_cursor(const std::string& path) {
  return dannan::encoding::base64url(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(path.data()), path.size()));
}

}  // namespace aonbharr::serve
