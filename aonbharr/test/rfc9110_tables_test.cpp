//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The RFC 9110 tables of fixtures/rfc9110_cases.h, checked against themselves and against the RFC
// before they are bound to Dannan's D1-D3: section 13.2.2's order of evaluation (by rows written
// from the RFC's text, apart from the oracle), sections 13.1.1-13.1.4's field semantics as the
// matrix encodes them, section 14.1.1's range positions, 14.4's Content-Range, and D1's bound on
// ranges. What a server answers is proved when the tables run through `Exchange::serve()`.

#include <gtest/gtest.h>

#include <algorithm>
#include <set>
#include <string>
#include <utility>

#include "fixtures/rfc9110_cases.h"

namespace aonbharr::fixtures {
namespace {

bool has_field(const Headers& headers, const std::string& name) {
  return std::any_of(headers.begin(), headers.end(), [&](const auto& field) { return field.first == name; });
}

bool cites_a_clause(const std::string& clause) { return clause.starts_with("RFC 9110 ") || clause.starts_with("D1: "); }

// The oracle against rows read straight from RFC 9110 13.2.2 and 13.1.3, not derived from it.
TEST(Rfc9110Tables, OracleAgreesWithRowsReadFromTheRfc) {
  using P = Precondition;
  const Truth absent = std::nullopt;
  struct Row {
    Method method;
    Conditions conditions;
    P expected;
  };
  const Row rows[] = {
      {Method::get, {absent, absent, absent, absent}, P::proceed},
      {Method::get, {false, absent, absent, absent}, P::failed},
      {Method::put, {false, absent, absent, absent}, P::failed},
      {Method::get, {false, absent, false, absent}, P::failed},  // step 1 before step 3
      {Method::get, {true, false, absent, absent}, P::proceed},  // step 2 only without If-Match
      {Method::get, {absent, false, absent, absent}, P::failed},
      {Method::get, {absent, absent, false, absent}, P::not_modified},
      {Method::head, {absent, absent, false, absent}, P::not_modified},
      {Method::put, {absent, absent, false, absent}, P::failed},
      {Method::get, {absent, absent, true, false}, P::proceed},  // step 4 only without If-None-Match
      {Method::get, {absent, absent, absent, false}, P::not_modified},
      {Method::put, {absent, absent, absent, false}, P::proceed},  // 13.1.3: GET and HEAD only
      {Method::get, {absent, true, absent, false}, P::not_modified},
      {Method::put, {true, true, true, true}, P::proceed},
  };
  for (const Row& row : rows) EXPECT_EQ(section_13_2_2(row.method, row.conditions), row.expected) << method_name(row.method);
}

TEST(Rfc9110Tables, MatrixCoversEveryCombinationOnce) {
  const auto matrix = conditional_matrix();
  ASSERT_EQ(matrix.size(), 3u * 81u);
  std::set<std::pair<int, Headers>> seen;
  for (const auto& c : matrix) {
    EXPECT_TRUE(seen.emplace(static_cast<int>(c.method), c.headers).second) << method_name(c.method);
    EXPECT_LE(c.headers.size(), 4u);
  }
}

// What the matrix sends must evaluate as the oracle assumed: each field true or false against the
// representation by 13.1.1-13.1.4.
TEST(Rfc9110Tables, ConditionHeadersEvaluateAsStated) {
  const Headers t = condition_headers({true, true, true, true});
  const Headers f = condition_headers({false, false, false, false});
  ASSERT_EQ(t.size(), 4u);
  ASSERT_EQ(f.size(), 4u);
  // If-Match is true when the tag matches strongly; If-None-Match is true when none matches.
  EXPECT_EQ(t[0], (std::pair<std::string, std::string>{"If-Match", std::string(etag)}));
  EXPECT_EQ(f[0].second, std::string(other_etag));
  EXPECT_EQ(t[2], (std::pair<std::string, std::string>{"If-None-Match", std::string(other_etag)}));
  EXPECT_EQ(f[2].second, std::string(etag));
  // Unmodified since the change itself is true; since a day before it, false. Modified since a day
  // before is true; since the change itself, false.
  EXPECT_EQ(t[1].second, std::string(last_modified));
  EXPECT_EQ(f[1].second, std::string(before));
  EXPECT_EQ(t[3].second, std::string(before));
  EXPECT_EQ(f[3].second, std::string(last_modified));
  EXPECT_TRUE(condition_headers({}).empty());
}

// The three dates are IMF-fixdate (RFC 9110 5.6.7) and in the order the cases rely on.
TEST(Rfc9110Tables, DatesAreImfFixdateInOrder) {
  for (const std::string_view date : {before, last_modified, now}) {
    ASSERT_EQ(date.size(), 29u) << date;
    EXPECT_EQ(date.substr(3, 2), ", ") << date;
    EXPECT_EQ(date.substr(7, 10), " Dec 2026 ") << date;
    EXPECT_TRUE(date.ends_with(" GMT")) << date;
  }
  EXPECT_LT(before.substr(5, 2), last_modified.substr(5, 2));
  EXPECT_LT(last_modified.substr(5, 2), now.substr(5, 2));
}

TEST(Rfc9110Tables, ConditionalCasesCiteTheirClauses) {
  for (const auto& c : conditional_cases()) {
    EXPECT_TRUE(cites_a_clause(c.clause)) << c.clause;
    EXPECT_FALSE(c.headers.empty()) << c.clause;
  }
}

TEST(Rfc9110Tables, RangeCasesAreWellFormed) {
  std::set<std::string> names;
  for (const auto& c : range_cases()) {
    EXPECT_TRUE(names.insert(c.name).second) << c.name;
    EXPECT_TRUE(cites_a_clause(c.clause)) << c.name;
    EXPECT_TRUE(has_field(c.headers, "Range") || has_field(c.headers, "If-Range")) << c.name;
    ASSERT_FALSE(c.allowed.empty()) << c.name;
    for (const auto& answer : c.allowed) {
      EXPECT_TRUE(answer.status == 200 || answer.status == 206 || answer.status == 304 || answer.status == 412 || answer.status == 416) << c.name;
      // Only a 206 carries parts (RFC 9110 14.4, 15.3.7); 416 and the others carry none.
      EXPECT_EQ(answer.status == 206, !answer.parts.empty()) << c.name;
      for (const Span& part : answer.parts) {
        // 14.1.1: positions are within the representation, first no greater than last.
        EXPECT_LE(part.first, part.last) << c.name;
        EXPECT_LT(part.last, c.length) << c.name;
      }
    }
  }
}

// D1's bound: the case that crosses it asks for exactly one range more than the bound.
TEST(Rfc9110Tables, TheBoundCaseAsksForOneMoreThanTheBound) {
  for (const auto& c : range_cases()) {
    if (c.name != "more ranges than the bound") continue;
    const std::string& value = c.headers.at(0).second;
    EXPECT_EQ(static_cast<std::size_t>(std::count(value.begin(), value.end(), ',')) + 1, most_ranges + 1);
    return;
  }
  FAIL() << "no case crosses the bound";
}

// RFC 9110 14.4: Content-Range for a part, and for an unsatisfied range.
TEST(Rfc9110Tables, ContentRangeIsFormattedAsTheRfcSays) {
  EXPECT_EQ(content_range({0, 499}, 10000), "bytes 0-499/10000");
  EXPECT_EQ(content_range({9999, 9999}, 10000), "bytes 9999-9999/10000");
  EXPECT_EQ(unsatisfied_range(10000), "bytes */10000");
  EXPECT_EQ(unsatisfied_range(0), "bytes */0");
}

}  // namespace
}  // namespace aonbharr::fixtures
