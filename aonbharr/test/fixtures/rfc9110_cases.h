//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What a request for one representation must be answered, by RFC 9110 sections 13 (conditional
// requests) and 14 (ranges), and by what Aonbharr asked of Dannan in D1 and D2
// (TODO/2026-12-06-requests.md). The cases are data, written from the RFC, before Dannan's
// `Exchange::serve()` and `evaluate()` exist; each names the clause it comes from. Once D3's design
// note fixes those signatures, a binding test runs every case through them. Until then
// rfc9110_tables_test.cpp checks the tables against themselves and the RFC's own counting.
//
// The representation is one fixed resource: `length` bytes, the strong entity tag `"v1"`, last
// modified at `last_modified`, served at `now`. Where the RFC leaves the server a choice, a case
// lists every answer it allows.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aonbharr::fixtures {

inline constexpr std::uint64_t length = 10000;
inline constexpr std::string_view etag = "\"v1\"";
inline constexpr std::string_view other_etag = "\"v0\"";
inline constexpr std::string_view weak_etag = "W/\"v1\"";
// IMF-fixdate (RFC 9110 5.6.7). The representation changed at `last_modified`; `before` is a day
// earlier; `now` is the server's clock.
inline constexpr std::string_view last_modified = "Sun, 06 Dec 2026 12:00:00 GMT";
inline constexpr std::string_view before = "Sat, 05 Dec 2026 12:00:00 GMT";
inline constexpr std::string_view now = "Mon, 07 Dec 2026 12:00:00 GMT";
inline constexpr std::string_view not_a_date = "yesterday";
// D1: the most ranges one request may ask for before it is answered whole.
inline constexpr std::size_t most_ranges = 16;

enum class Method { get, head, put };

inline const char* method_name(Method method) {
  switch (method) {
    case Method::get:
      return "GET";
    case Method::head:
      return "HEAD";
    case Method::put:
      return "PUT";
  }
  return "?";
}

using Headers = std::vector<std::pair<std::string, std::string>>;

// D2's `evaluate()`: what RFC 9110 13.2.2 decides before the method itself runs.
enum class Precondition { proceed, not_modified, failed };

struct ConditionalCase {
  std::string clause;
  Method method;
  Headers headers;
  Precondition expected;
};

// One of the four precondition fields: absent, or present and evaluating to true or false
// against the representation.
using Truth = std::optional<bool>;

struct Conditions {
  Truth if_match;
  Truth if_unmodified_since;
  Truth if_none_match;
  Truth if_modified_since;
};

// RFC 9110 13.2.2, its steps transcribed: the oracle the matrix's expectations come from. A test
// oracle, not a server: Dannan evaluates the fields themselves.
inline Precondition section_13_2_2(Method method, const Conditions& c) {
  const bool get_or_head = method == Method::get || method == Method::head;
  // Step 1, else step 2: If-Unmodified-Since only when If-Match is absent.
  if (c.if_match) {
    if (!*c.if_match) return Precondition::failed;
  } else if (c.if_unmodified_since) {
    if (!*c.if_unmodified_since) return Precondition::failed;
  }
  // Step 3, else step 4: If-Modified-Since only when If-None-Match is absent, and only for GET
  // and HEAD (13.1.3).
  if (c.if_none_match) {
    if (!*c.if_none_match) return get_or_head ? Precondition::not_modified : Precondition::failed;
  } else if (c.if_modified_since && get_or_head) {
    if (!*c.if_modified_since) return Precondition::not_modified;
  }
  return Precondition::proceed;
}

// The field values that evaluate as `c` says against the representation.
inline Headers condition_headers(const Conditions& c) {
  Headers out;
  if (c.if_match) out.emplace_back("If-Match", std::string(*c.if_match ? etag : other_etag));
  // Not modified since a time at or after the change is true; since a time before it, false.
  if (c.if_unmodified_since) out.emplace_back("If-Unmodified-Since", std::string(*c.if_unmodified_since ? last_modified : before));
  if (c.if_none_match) out.emplace_back("If-None-Match", std::string(*c.if_none_match ? other_etag : etag));
  if (c.if_modified_since) out.emplace_back("If-Modified-Since", std::string(*c.if_modified_since ? before : last_modified));
  return out;
}

// Every combination of the four fields (absent, true, false), for GET, HEAD and PUT: D2's "done
// when", 243 cases.
inline std::vector<ConditionalCase> conditional_matrix() {
  const Truth values[] = {std::nullopt, true, false};
  std::vector<ConditionalCase> out;
  for (const Method method : {Method::get, Method::head, Method::put})
    for (const Truth a : values)
      for (const Truth b : values)
        for (const Truth c : values)
          for (const Truth d : values) {
            const Conditions conditions{a, b, c, d};
            out.push_back({"RFC 9110 13.2.2", method, condition_headers(conditions), section_13_2_2(method, conditions)});
          }
  return out;
}

// What the matrix cannot say: the field values themselves, compared and parsed as the RFC says.
inline std::vector<ConditionalCase> conditional_cases() {
  const std::string lm(last_modified);
  return {
      {"RFC 9110 13.1.1: If-Match * is true when a current representation exists", Method::get, {{"If-Match", "*"}}, Precondition::proceed},
      {"RFC 9110 13.1.1: If-Match compares strongly, so a weak tag never matches", Method::get, {{"If-Match", std::string(weak_etag)}}, Precondition::failed},
      {"RFC 9110 13.1.1: If-Match is true when any listed tag matches", Method::put, {{"If-Match", "\"v0\", \"v1\""}}, Precondition::proceed},
      {"RFC 9110 13.1.2: If-None-Match compares weakly", Method::get, {{"If-None-Match", std::string(weak_etag)}}, Precondition::not_modified},
      {"RFC 9110 13.1.2: If-None-Match * is false when a current representation exists", Method::put, {{"If-None-Match", "*"}}, Precondition::failed},
      {"RFC 9110 13.1.2: If-None-Match false on HEAD is 304", Method::head, {{"If-None-Match", std::string(etag)}}, Precondition::not_modified},
      {"RFC 9110 13.1.3: If-Modified-Since is ignored on a method other than GET or HEAD", Method::put, {{"If-Modified-Since", lm}}, Precondition::proceed},
      {"RFC 9110 13.1.3: an If-Modified-Since that is not a valid HTTP-date is ignored",
       Method::get,
       {{"If-Modified-Since", std::string(not_a_date)}},
       Precondition::proceed},
      {"RFC 9110 13.1.4: an If-Unmodified-Since that is not a valid HTTP-date is ignored",
       Method::get,
       {{"If-Unmodified-Since", std::string(not_a_date)}},
       Precondition::proceed},
      {"RFC 9110 13.2.2 step 2: If-Unmodified-Since is ignored when If-Match is present",
       Method::get,
       {{"If-Match", std::string(etag)}, {"If-Unmodified-Since", std::string(before)}},
       Precondition::proceed},
      {"RFC 9110 13.2.2 step 4: If-Modified-Since is ignored when If-None-Match is present",
       Method::get,
       {{"If-None-Match", std::string(other_etag)}, {"If-Modified-Since", lm}},
       Precondition::proceed},
      {"RFC 9110 13.2.2: If-Match is evaluated before If-None-Match",
       Method::get,
       {{"If-Match", std::string(other_etag)}, {"If-None-Match", std::string(etag)}},
       Precondition::failed},
  };
}

// A byte range as Content-Range states it: first and last positions, inclusive.
struct Span {
  std::uint64_t first;
  std::uint64_t last;
  bool operator==(const Span&) const = default;
};

// One answer a case allows. A 206's parts are in the order sent: one part is a single-part 206
// with Content-Range, more are multipart/byteranges (RFC 9110 14.6, 15.3.7). 200 is the whole
// representation; 304, 412 and 416 carry none of it, 416 with Content-Range `bytes */length`.
struct RangeAnswer {
  int status;
  std::vector<Span> parts;
};

struct RangeCase {
  std::string name;
  std::string clause;
  std::uint64_t length;
  Method method;
  Headers headers;
  std::vector<RangeAnswer> allowed;
};

inline std::string content_range(const Span& span, std::uint64_t of) {
  return "bytes " + std::to_string(span.first) + "-" + std::to_string(span.last) + "/" + std::to_string(of);
}

inline std::string unsatisfied_range(std::uint64_t of) { return "bytes */" + std::to_string(of); }

// D1's "done when" and the RFC's edges, against the representation above.
inline std::vector<RangeCase> range_cases() {
  const auto range = [](std::string value) { return Headers{{"Range", std::move(value)}}; };
  const auto with_if_range = [](std::string condition) { return Headers{{"Range", "bytes=0-499"}, {"If-Range", std::move(condition)}}; };
  const RangeAnswer whole{200, {}};
  const RangeAnswer first_500{206, {{0, 499}}};
  std::string too_many = "bytes=";
  for (std::size_t i = 0; i <= most_ranges; ++i) too_many += (i == 0 ? "" : ",") + std::to_string(i * 2) + "-" + std::to_string(i * 2);
  return {
      {"first bytes", "RFC 9110 14.1.2", length, Method::get, range("bytes=0-499"), {first_500}},
      {"a middle span", "RFC 9110 14.1.2", length, Method::get, range("bytes=500-999"), {{206, {{500, 999}}}}},
      {"one byte", "RFC 9110 14.1.2", length, Method::get, range("bytes=0-0"), {{206, {{0, 0}}}}},
      {"open-ended", "RFC 9110 14.1.2", length, Method::get, range("bytes=9500-"), {{206, {{9500, 9999}}}}},
      {"suffix", "RFC 9110 14.1.2", length, Method::get, range("bytes=-500"), {{206, {{9500, 9999}}}}},
      {"suffix longer than the representation", "RFC 9110 14.1.2", length, Method::get, range("bytes=-20000"), {{206, {{0, 9999}}}}},
      {"past the end", "RFC 9110 14.1.1: a last-pos past the end means the end", length, Method::get, range("bytes=9500-20000"), {{206, {{9500, 9999}}}}},
      {"unsatisfiable", "RFC 9110 14.1.1, 15.5.17", length, Method::get, range("bytes=10000-10100"), {{416, {}}}},
      {"zero-length suffix", "RFC 9110 14.1.1: a suffix-range is satisfiable only with a non-zero length", length, Method::get, range("bytes=-0"), {{416, {}}}},
      {"zero-length representation", "RFC 9110 14.1.1, 15.5.17", 0, Method::get, range("bytes=0-0"), {{416, {}}}},
      {"several", "RFC 9110 14.6", length, Method::get, range("bytes=0-99,200-299"), {{206, {{0, 99}, {200, 299}}}}},
      {"several, sent in the order asked",
       "RFC 9110 14.6: parts in the order of the range-specs",
       length,
       Method::get,
       range("bytes=500-599,0-99"),
       {{206, {{500, 599}, {0, 99}}}}},
      {"several, one unsatisfiable",
       "RFC 9110 14.1.1, 14.6: the unsatisfiable range is left out",
       length,
       Method::get,
       range("bytes=0-99,20000-20100"),
       {{206, {{0, 99}}}}},
      {"overlapping",
       "RFC 9110 14.2: a server may coalesce overlapping ranges, or ignore them",
       length,
       Method::get,
       range("bytes=0-499,400-999"),
       {{206, {{0, 999}}}, {206, {{0, 499}, {400, 999}}}, whole}},
      {"more ranges than the bound",
       "D1: more than most_ranges is answered whole (RFC 9110 14.2 allows ignoring)",
       length,
       Method::get,
       range(too_many),
       {whole}},
      {"another unit", "RFC 9110 14.2: a range unit the server does not support is ignored", length, Method::get, range("items=0-5"), {whole}},
      {"bad syntax", "RFC 9110 14.2: an invalid ranges-specifier is ignored", length, Method::get, range("bytes=abc"), {whole}},
      {"descending", "RFC 9110 14.1.1: last-pos below first-pos is invalid", length, Method::get, range("bytes=500-400"), {whole}},
      {"HEAD ignores Range", "RFC 9110 14.2: Range is ignored on a method other than GET", length, Method::head, range("bytes=0-499"), {whole}},
      {"If-Range strong match", "RFC 9110 13.1.5", length, Method::get, with_if_range(std::string(etag)), {first_500}},
      {"If-Range miss",
       "RFC 9110 13.1.5: a failed If-Range sends the whole representation",
       length,
       Method::get,
       with_if_range(std::string(other_etag)),
       {whole}},
      {"If-Range weak tag", "RFC 9110 13.1.5: If-Range compares strongly", length, Method::get, with_if_range(std::string(weak_etag)), {whole}},
      {"If-Range date match", "RFC 9110 13.1.5: an exact match of Last-Modified", length, Method::get, with_if_range(std::string(last_modified)), {first_500}},
      {"If-Range date miss", "RFC 9110 13.1.5", length, Method::get, with_if_range(std::string(before)), {whole}},
      {"If-Range without Range", "RFC 9110 13.1.5: If-Range is ignored without Range", length, Method::get, {{"If-Range", std::string(etag)}}, {whole}},
      {"If-None-Match before Range",
       "RFC 9110 13.2.2: preconditions are evaluated before Range",
       length,
       Method::get,
       Headers{{"If-None-Match", std::string(etag)}, {"Range", "bytes=0-499"}},
       {{304, {}}}},
      {"If-Match before Range",
       "RFC 9110 13.2.2: preconditions are evaluated before Range",
       length,
       Method::get,
       Headers{{"If-Match", std::string(other_etag)}, {"Range", "bytes=0-499"}},
       {{412, {}}}},
  };
}

}  // namespace aonbharr::fixtures
