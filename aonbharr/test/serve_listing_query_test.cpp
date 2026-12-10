//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// TODO/2026-12-07-namespace-and-entries.md, "The listing": what a query may ask for. RFC 4648 5
// (base64url) and 3.5 (one spelling to each value).

#include <gtest/gtest.h>

#include <map>
#include <string>

#include "aonbharr/names/path.h"
#include "aonbharr/serve/listing_query.h"

namespace aonbharr::serve {
namespace {

using Query = std::multimap<std::string, std::string>;

TEST(ServeListingQuery, NothingAskedIsTheWholeTenant) { EXPECT_EQ(read_listing_query({}), (ListingQuery{"/", std::nullopt})); }

TEST(ServeListingQuery, ADirectoryIsTakenInNormalForm) {
  EXPECT_EQ(read_listing_query(Query{{"under", "/docs/"}}).under, "/docs/");
  EXPECT_EQ(read_listing_query(Query{{"under", "/a/../%7euser/caf%c3%a9/"}}).under, "/~user/caf%C3%A9/");
}

TEST(ServeListingQuery, ACursorGoesOnFromItsPath) {
  for (const std::string path : {"/docs/1", "/docs/caf%C3%A9", "/docs/sub/"}) {
    const auto cursor = listing_cursor(path);
    EXPECT_EQ(cursor.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"), std::string::npos) << "safe in a query as it is";
    EXPECT_EQ(read_listing_query(Query{{"under", "/docs/"}, {"after", cursor}}), (ListingQuery{"/docs/", path}));
  }
  const std::string longest = "/" + std::string(names::path_max_bytes - 1, 'a');
  EXPECT_EQ(read_listing_query(Query{{"after", listing_cursor(longest)}}).after, longest);
}

TEST(ServeListingQuery, RefusesWhatItDoesNotUnderstand) {
  for (const Query& query : {
           Query{{"other", "1"}},
           Query{{"under", "/a/"}, {"under", "/a/"}},
           Query{{"after", "L2E"}, {"after", "L2E"}},
           Query{{"under", ""}},
           Query{{"under", "/a"}},
           Query{{"under", "a/"}},
           Query{{"under", "/a b/"}},
           Query{{"under", "/a//"}},
           Query{{"after", ""}},
           Query{{"after", "L2E="}},                     // padded
           Query{{"after", "L2F"}},                      // /a again, its spare bits set
           Query{{"after", "L2E!"}},                     // outside the alphabet
           Query{{"after", listing_cursor("/a/../b")}},  // not in normal form
           Query{{"after", listing_cursor("a")}},        // not a path
           Query{{"under", "/a/"}, {"after", listing_cursor("/b/1")}},
           Query{{"after", listing_cursor("/" + std::string(names::path_max_bytes, 'a'))}},
       })
    EXPECT_THROW(read_listing_query(query), BadQuery) << query.begin()->first << "=" << query.begin()->second.substr(0, 40);
}

TEST(ServeListingQuery, ARefusalNeverCarriesTheValue) {
  try {
    read_listing_query(Query{{"under", "/sekrit"}});
    FAIL();
  } catch (const BadQuery& why) {
    EXPECT_EQ(std::string(why.what()).find("sekrit"), std::string::npos);
    EXPECT_NE(std::string(why.what()).find("under"), std::string::npos);
  }
}

}  // namespace
}  // namespace aonbharr::serve
