//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// ../tir-admin/docs/admin-api.md, "Lists": what a listing's query may ask for, the page, the order,
// the filters and the search, and a cursor that carries what it was read under.
// TODO/2026-12-14-admin-api.md (the listing); TODO/2026-12-06-requests.md, G10 (the order).
// RFC 4648 5 (base64url) and 3.5 (one spelling to each value).

#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "aonbharr/names/path.h"
#include "aonbharr/serve/listing_query.h"
#include "dannan/encoding/base.h"

namespace aonbharr::serve {
namespace {

using Query = std::multimap<std::string, std::string>;
namespace json = dannan::json;

std::string base64url(const std::string& text) {
  return dannan::encoding::base64url(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(text.data()), text.size()));
}

// The message of the refusal, or "accepted".
std::string refusal(const Query& query, ListingBounds bounds = {}) {
  try {
    read_listing_query(query, bounds);
    return "accepted";
  } catch (const BadQuery& why) {
    return why.what();
  }
}

TEST(ServeListingQuery, NothingAskedIsTheWholeTenant) {
  ListingQuery whole;
  whole.limit = 100;
  EXPECT_EQ(read_listing_query({}), whole);
}

TEST(ServeListingQuery, ADirectoryIsTakenInNormalForm) {
  EXPECT_EQ(read_listing_query(Query{{"under", "/docs/"}}).under, "/docs/");
  EXPECT_EQ(read_listing_query(Query{{"under", "/a/../%7euser/caf%c3%a9/"}}).under, "/~user/caf%C3%A9/");
}

TEST(ServeListingQuery, ACursorGoesOnFromItsPath) {
  const auto asked = read_listing_query(Query{{"under", "/docs/"}});
  for (const std::string path : {"/docs/1", "/docs/caf%C3%A9", "/docs/sub/", "/docs/sub/deeper/x"}) {
    const auto cursor = listing_cursor(asked, path);
    EXPECT_EQ(cursor.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"), std::string::npos) << "safe in a query as it is";
    EXPECT_EQ(read_listing_query(Query{{"under", "/docs/"}, {"cursor", cursor}}).after, path);
  }
  const std::string longest = "/" + std::string(names::path_max_bytes - 1, 'a');
  EXPECT_EQ(read_listing_query(Query{{"cursor", listing_cursor(read_listing_query({}), longest)}}).after, longest);
}

TEST(ServeListingQuery, RefusesWhatItDoesNotUnderstand) {
  const auto root = read_listing_query({});
  const auto cursor = [&](const std::string& place) { return listing_cursor(root, place); };
  for (const Query& query : {
           Query{{"other", "1"}},
           Query{{"after", cursor("/a")}},  // the older name
           Query{{"under", "/a/"}, {"under", "/a/"}},
           Query{{"cursor", cursor("/a")}, {"cursor", cursor("/a")}},
           Query{{"under", ""}},
           Query{{"under", "/a"}},
           Query{{"under", "a/"}},
           Query{{"under", "/a b/"}},
           Query{{"under", "/a//"}},
           Query{{"cursor", ""}},
           Query{{"cursor", cursor("/a") + "="}},                         // padded
           Query{{"cursor", cursor("/a") + "!"}},                         // outside the alphabet
           Query{{"cursor", base64url("/a")}},                            // the older cursor: a bare path
           Query{{"cursor", base64url("[1, \"/\", [], null, \"/a\"]")}},  // another spelling of one
           Query{{"cursor", cursor("/a/../b")}},                          // not in normal form
           Query{{"cursor", cursor("a")}},                                // not a path
           Query{{"cursor", cursor("/")}},                                // the directory itself
           Query{{"under", "/a/"}, {"cursor", listing_cursor(read_listing_query(Query{{"under", "/a/"}}), "/b/1")}},
           Query{{"cursor", cursor("/" + std::string(names::path_max_bytes, 'a'))}},
       })
    EXPECT_NE(refusal(query), "accepted") << query.begin()->first << "=" << query.begin()->second.substr(0, 40);
}

TEST(ServeListingQuery, ARefusalNeverCarriesTheValue) {
  for (const Query& query : {Query{{"under", "/sekrit"}}, Query{{"sort", "sekrit"}}, Query{{"filter[sekrit]", "1"}}, Query{{"sekrit", "1"}},
                             Query{{"filter[length]", "sekrit"}}, Query{{"limit", "sekrit"}}}) {
    const auto why = refusal(query);
    EXPECT_NE(why, "accepted");
    EXPECT_EQ(why.find("sekrit"), std::string::npos) << why;
  }
  EXPECT_NE(refusal(Query{{"under", "/sekrit"}}).find("under"), std::string::npos);
}

TEST(ServeListingQuery, TheLimitIsAWholeNumberFromOneCutToTheCeiling) {
  const auto limit = [](const std::string& value, ListingBounds bounds = {}) { return read_listing_query(Query{{"limit", value}}, bounds).limit; };
  EXPECT_EQ(limit("1"), 1u);
  EXPECT_EQ(limit("250"), 250u);
  EXPECT_EQ(limit("1000"), 1000u);
  EXPECT_EQ(limit("1001"), 1000u);
  EXPECT_EQ(limit("99999999999999999999999999"), 1000u);
  EXPECT_EQ(limit("7000", ListingBounds{.limit_default = 10, .limit_max = 5000}), 5000u);
  EXPECT_EQ(read_listing_query({}, ListingBounds{.limit_default = 10, .limit_max = 5000}).limit, 10u);
  for (const std::string value : {"0", "-1", "1.5", "", "01", "+5", " 5", "5 ", "1e3", "x"}) EXPECT_NE(refusal(Query{{"limit", value}}), "accepted") << value;
}

// G10: the store keeps a directory in the order of its paths' bytes, and no other yet.
TEST(ServeListingQuery, ItSortsByPathAndRefusesAnotherOrderNamingTheStore) {
  EXPECT_EQ(refusal(Query{{"sort", "path"}}), "accepted");
  for (const std::string sort : {"-path", "length", "-modified", "media_type", "access", "principal", "sha256", "unreadable", "path,length", "length,path"}) {
    const auto why = refusal(Query{{"sort", sort}});
    EXPECT_NE(why.find("G10"), std::string::npos) << sort << ": " << why;
  }
  for (const std::string sort : {"", "nonsense", "path,", ",path", "--path", "path,nonsense"}) {
    const auto why = refusal(Query{{"sort", sort}});
    EXPECT_NE(why, "accepted") << sort;
    EXPECT_EQ(why.find("G10"), std::string::npos) << sort << ": " << why;
  }
}

TEST(ServeListingQuery, AFilterIsOnAFieldOfTheItemsByWhatItsKindTakes) {
  const auto asked = read_listing_query(Query{
      {"filter[media_type]", "text/html,text/css"}, {"filter[length][gte]", "10"}, {"filter[modified][lt]", "1765584000.5"}, {"filter[access]", "everyone"}});
  EXPECT_EQ(asked.filters, (std::vector<ListFilter>{
                               {"access", Compare::equal, {"everyone"}},
                               {"length", Compare::gte, {"10"}},
                               {"media_type", Compare::equal, {"text/html", "text/css"}},
                               {"modified", Compare::lt, {"1765584000.5"}},
                           }));
  for (const auto& [name, value] : std::vector<std::pair<std::string, std::string>>{
           {"filter[access]", "public"},      // not one of its values
           {"filter[length]", "abc"},         // not a number
           {"filter[length][gt]", ""},        // no number
           {"filter[length][gt]", "1,2"},     // a comparison takes one
           {"filter[length]", "1,,2"},        // an empty value
           {"filter[media_type][gt]", "a"},   // a string is not compared
           {"filter[nope]", "1"},             // not a field of the items
           {"filter[length][between]", "1"},  // not a comparison
           {"filter[length", "1"},            // not a filter's name
           {"filter[length][gt][x]", "1"},
           {"filter[]", "1"},
       })
    EXPECT_NE(refusal(Query{{name, value}}), "accepted") << name << "=" << value;
}

TEST(ServeListingQuery, KeepsWhatPassesEveryFilterAndTheSearch) {
  const json::object file{{"path", "/docs/Read.ME"}, {"length", 42},    {"media_type", "text/plain"}, {"modified", 1765584000}, {"access", "everyone"},
                          {"principal", "deploy"},   {"sha256", "ab12"}};
  const json::object directory{{"path", "/docs/sub/"}};
  const auto keeps_them = [&](const Query& query) {
    const auto asked = read_listing_query(query);
    return std::make_pair(keeps(asked, file), keeps(asked, directory));
  };
  EXPECT_EQ(keeps_them({}), std::make_pair(true, true));
  EXPECT_EQ(keeps_them(Query{{"filter[media_type]", "text/html,text/plain"}}), std::make_pair(true, false));
  EXPECT_EQ(keeps_them(Query{{"filter[media_type]", "text/html"}}), std::make_pair(false, false));
  EXPECT_EQ(keeps_them(Query{{"filter[length]", "42"}}), std::make_pair(true, false));
  EXPECT_EQ(keeps_them(Query{{"filter[length]", "42.0"}}), std::make_pair(true, false));
  EXPECT_EQ(keeps_them(Query{{"filter[length][gt]", "41.5"}}), std::make_pair(true, false));
  EXPECT_EQ(keeps_them(Query{{"filter[length][gt]", "42"}}), std::make_pair(false, false));
  EXPECT_EQ(keeps_them(Query{{"filter[length][gte]", "42"}, {"filter[length][lte]", "42"}}), std::make_pair(true, false));
  EXPECT_EQ(keeps_them(Query{{"filter[length][lt]", "-1"}}), std::make_pair(false, false));
  EXPECT_EQ(keeps_them(Query{{"filter[path]", "/docs/sub/"}}), std::make_pair(false, true));
  EXPECT_EQ(keeps_them(Query{{"q", "read"}}), std::make_pair(true, false));
  EXPECT_EQ(keeps_them(Query{{"q", "DEPLOY"}}), std::make_pair(true, false));
  EXPECT_EQ(keeps_them(Query{{"q", "/docs/"}}), std::make_pair(true, true));
  EXPECT_EQ(keeps_them(Query{{"q", "42"}}), std::make_pair(false, false)) << "a number is not a text field";
  EXPECT_EQ(keeps_them(Query{{"q", "deploy"}, {"filter[length][gt]", "100"}}), std::make_pair(false, false));
}

TEST(ServeListingQuery, ACursorIsRefusedWithAnotherDirectoryFilterOrSearch) {
  const Query asked{{"under", "/docs/"}, {"filter[length][gt]", "1"}, {"q", "a"}};
  const auto cursor = listing_cursor(read_listing_query(asked), "/docs/x");
  const auto with = [&](Query query) {
    query.emplace("cursor", cursor);
    return refusal(query);
  };
  EXPECT_EQ(with(asked), "accepted");
  auto more = asked;
  more.emplace("limit", "7");
  more.emplace("sort", "path");
  EXPECT_EQ(with(more), "accepted") << "the page's size and the order it has are not what it was read under";
  for (const Query& other : {
           Query{{"under", "/docs/"}, {"filter[length][gt]", "1"}},
           Query{{"under", "/docs/"}, {"filter[length][gt]", "2"}, {"q", "a"}},
           Query{{"under", "/docs/"}, {"filter[length][gt]", "1"}, {"q", "b"}},
           Query{{"under", "/docs/"}, {"filter[length][gt]", "1"}, {"filter[access]", "everyone"}, {"q", "a"}},
           Query{{"under", "/"}, {"filter[length][gt]", "1"}, {"q", "a"}},
       })
    EXPECT_NE(with(other), "accepted");
}

// A list held whole, the tenants, sorts and filters on every field of its items that is a string or a
// number ("Lists": "A list sorts and filters on every field of its items that is a string, number,
// boolean or time"), and on nothing else.
std::string tenant_refusal(const Query& query) {
  try {
    read_list_query(query, tenant_list());
    return "accepted";
  } catch (const BadQuery& why) {
    return why.what();
  }
}

TEST(ServeListingQuery, ATenantListSortsOnEveryScalarFieldEitherWay) {
  EXPECT_TRUE(read_list_query({}, tenant_list()).sort.empty()) << "the default order, by id";
  EXPECT_EQ(read_list_query(Query{{"sort", "upload_max,-id"}}, tenant_list()).sort, (std::vector<SortKey>{{"upload_max", false}, {"id", true}}));
  for (const std::string sort : {"id", "-id", "durability", "-entries_max", "upload_max", "cache", "index", "-fallback"})
    EXPECT_EQ(tenant_refusal(Query{{"sort", sort}}), "accepted") << sort;
  for (const std::string sort : {"hosts", "headers", "upload_keys", "fallback_except", "nonsense", "path", "id,id", "id,-id", "", "-", "id,", ",id", "--id"}) {
    const auto why = tenant_refusal(Query{{"sort", sort}});
    EXPECT_NE(why, "accepted") << sort;
    EXPECT_EQ(why.find("G10"), std::string::npos) << sort << ": a list held whole sorts itself: " << why;
  }
  EXPECT_NE(tenant_refusal(Query{{"under", "/"}}), "accepted") << "the tenants are no directory";
}

TEST(ServeListingQuery, ATenantListFiltersOnItsScalarFields) {
  const auto asked = read_list_query(Query{{"filter[durability]", "durable"}, {"filter[entries_max][gt]", "10"}, {"filter[id]", "acme,other"}}, tenant_list());
  EXPECT_EQ(asked.filters, (std::vector<ListFilter>{
                               {"durability", Compare::equal, {"durable"}},
                               {"entries_max", Compare::gt, {"10"}},
                               {"id", Compare::equal, {"acme", "other"}},
                           }));
  for (const auto& [name, value] : std::vector<std::pair<std::string, std::string>>{
           {"filter[durability]", "public"},  // not one of its values
           {"filter[durability][gt]", "durable"},
           {"filter[id][gt]", "a"},
           {"filter[hosts]", "acme.org"},  // not a string, a number or a state
           {"filter[upload_keys]", "ci"},
           {"filter[length]", "1"},  // a path's, not a tenant's
       })
    EXPECT_NE(tenant_refusal(Query{{name, value}}), "accepted") << name << "=" << value;
}

TEST(ServeListingQuery, TheOrderIsTotalWithNullLastAndTheKeyBreakingTies) {
  const json::object a{{"id", "a"}, {"durability", "durable"}, {"upload_max", 5}, {"fallback", "/x"}};
  const json::object b{{"id", "b"}, {"durability", "replicated"}, {"upload_max", 5}, {"fallback", nullptr}};
  const json::object c{{"id", "c"}, {"durability", "durable"}, {"upload_max", 40}, {"fallback", "/a"}};
  const auto order = [&](const std::string& sort) {
    const auto asked = read_list_query(sort.empty() ? Query{} : Query{{"sort", sort}}, tenant_list());
    std::vector<json::object> items{c, b, a};
    std::stable_sort(items.begin(), items.end(), [&](const json::object& x, const json::object& y) { return comes_before(asked, tenant_list(), x, y); });
    std::string out;
    for (const auto& item : items) out += item.at("id").as_string();
    return out;
  };
  EXPECT_EQ(order(""), "abc");
  EXPECT_EQ(order("-id"), "cba");
  EXPECT_EQ(order("upload_max"), "abc") << "5 and 5 tie, broken by the id";
  EXPECT_EQ(order("-upload_max"), "cab") << "the tie is broken by the id ascending";
  EXPECT_EQ(order("durability"), "bac") << "a state sorts in the order its values are listed: replicated, durable";
  EXPECT_EQ(order("-durability,-id"), "cab");
  EXPECT_EQ(order("fallback"), "cab") << "a null after every value";
  EXPECT_EQ(order("-fallback"), "acb") << "a null after every value, descending too";
  EXPECT_FALSE(comes_before(read_list_query({}, tenant_list()), tenant_list(), a, a));
}

TEST(ServeListingQuery, ATenantListsCursorCarriesItsOrderAndGoesOnFromItsItem) {
  const Query asked_query{{"sort", "-upload_max"}, {"filter[durability]", "durable"}, {"q", "org"}};
  const auto asked = read_list_query(asked_query, tenant_list());
  const json::object last{{"id", "m"}, {"durability", "durable"}, {"upload_max", 10}, {"hosts", json::array{"m.org"}}};
  const auto cursor = list_cursor(asked, tenant_list(), last);
  EXPECT_EQ(cursor.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"), std::string::npos);
  auto resumed_query = asked_query;
  resumed_query.emplace("cursor", cursor);
  resumed_query.emplace("limit", "3");
  const auto resumed = read_list_query(resumed_query, tenant_list());
  EXPECT_TRUE(resumed.after_item.has_value());
  EXPECT_TRUE(past_cursor(asked, tenant_list(), last)) << "no cursor: every item is on the page";
  EXPECT_FALSE(past_cursor(resumed, tenant_list(), last)) << "the item it was given is not after itself";
  EXPECT_FALSE(past_cursor(resumed, tenant_list(), json::object{{"id", "z"}, {"upload_max", 11}}));
  EXPECT_FALSE(past_cursor(resumed, tenant_list(), json::object{{"id", "a"}, {"upload_max", 10}}));
  EXPECT_TRUE(past_cursor(resumed, tenant_list(), json::object{{"id", "n"}, {"upload_max", 10}}));
  EXPECT_TRUE(past_cursor(resumed, tenant_list(), json::object{{"id", "a"}, {"upload_max", 9}}));
  EXPECT_TRUE(past_cursor(resumed, tenant_list(), json::object{{"id", "a"}})) << "a null after every value";

  for (Query other : {
           Query{{"sort", "upload_max"}, {"filter[durability]", "durable"}, {"q", "org"}},
           Query{{"filter[durability]", "durable"}, {"q", "org"}},
           Query{{"sort", "-upload_max"}, {"q", "org"}},
           Query{{"sort", "-upload_max"}, {"filter[durability]", "durable"}},
       }) {
    other.emplace("cursor", cursor);
    EXPECT_NE(tenant_refusal(other), "accepted") << "a cursor carries its list's sort and filter";
  }
  EXPECT_NE(tenant_refusal(Query{{"cursor", listing_cursor(read_listing_query({}), "/a")}}), "accepted") << "a listing's cursor is no tenant list's";
  EXPECT_NE(refusal(Query{{"cursor", list_cursor(read_list_query({}, tenant_list()), tenant_list(), last)}}), "accepted") << "nor the other way";
}

TEST(ServeListingQuery, TheTenantsSearchCoversTheirHosts) {
  const json::object tenant{{"id", "acme"},          {"hosts", json::array{"www.Example.org", "cdn.example.net"}},
                            {"cache", "max-age=60"}, {"index", "index.html"},
                            {"fallback", ""},        {"upload_max", 100}};
  const auto search = [&](const std::string& text) { return keeps(read_list_query(Query{{"q", text}}, tenant_list()), tenant_list(), tenant); };
  EXPECT_TRUE(search("ACME"));
  EXPECT_TRUE(search("example.net"));
  EXPECT_TRUE(search("www.example"));
  EXPECT_TRUE(search("max-age"));
  EXPECT_FALSE(search("100")) << "a number is not a text field";
  EXPECT_FALSE(search("nowhere"));
}

}  // namespace
}  // namespace aonbharr::serve
