//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// Cache-Control as an upload and a setting give it, against RFC 9111 5.2 (names in any case, an
// argument as a token or a quoted string), 1.2.2 (delta-seconds), RFC 9110 5.3 and 5.6.1.2 (lines
// combined, empty elements passed over), and the note TODO/2026-12-07-namespace-and-entries.md, "A
// single-page app": what cannot be kept is refused by name, never dropped.

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/serve/cache_control.h"
#include "aonbharr/serve/field_text.h"

namespace {

using aonbharr::names::CachePolicy;
using aonbharr::serve::AskedCache;
using aonbharr::serve::cache_control;
using aonbharr::serve::header_line_default_bytes;
using aonbharr::serve::read_cache_control;

AskedCache of(CachePolicy policy) { return {policy, {}}; }

// The operator's bound, http.header_line_bytes; nginx's one header line by default.
AskedCache ask(const std::vector<std::string_view>& lines, std::size_t bound = header_line_default_bytes) { return read_cache_control(lines, bound); }

}  // namespace

TEST(ServeCacheControl, ReadsEachDirective) {
  EXPECT_EQ(ask({"no-store"}), of({.no_store = true}));
  EXPECT_EQ(ask({"no-cache"}), of({.no_cache = true}));
  EXPECT_EQ(ask({"immutable"}), of({.immutable = true}));
  EXPECT_EQ(ask({"max-age=0"}), of({.max_age = 0}));
  EXPECT_EQ(ask({"max-age=31536000, immutable"}), of({.immutable = true, .max_age = 31536000}));
  EXPECT_EQ(ask({"max-age=4294967295"}), of({.max_age = UINT32_MAX}));
}

TEST(ServeCacheControl, ReadsTheFieldsSyntax) {
  const auto wanted = of({.immutable = true, .max_age = 60});
  EXPECT_EQ(ask({"Max-Age=60,IMMUTABLE"}), wanted);
  EXPECT_EQ(ask({"max-age=\"60\" ,\timmutable"}), wanted);
  EXPECT_EQ(ask({"immutable", "max-age=060"}), wanted);
  EXPECT_EQ(ask({" , immutable,, max-age=60, "}), wanted);
}

TEST(ServeCacheControl, SaysNothingWhenNothingIsInIt) {
  const std::vector<std::vector<std::string_view>> nothing = {{}, {""}, {" , "}, {"", ""}};
  for (const auto& lines : nothing) EXPECT_EQ(ask(lines), AskedCache{}) << lines.size();
}

TEST(ServeCacheControl, RefusesWhatItCannotKeepAndNamesIt) {
  struct Case {
    std::string field;
    std::string named;
  };
  const std::vector<Case> cases = {
      {"public, max-age=60", "public"},
      {"private", "private"},
      {"S-MaxAge=60", "s-maxage"},
      {"must-revalidate", "must-revalidate"},
      {"no-store, no-store", "no-store"},
      {"max-age=1, max-age=1", "max-age"},
      {"no-cache=\"set-cookie\"", "no-cache"},
      {"no-cache=\"a, b\"", "no-cache"},
      {"immutable=1", "immutable"},
      {"max-age", "max-age"},
      {"max-age=", "max-age"},
      {"max-age=\"\"", "max-age"},
      {"max-age=\"", "max-age"},
      {"max-age=\"60", "max-age"},
      {"max-age=-1", "max-age"},
      {"max-age=+1", "max-age"},
      {"max-age=1.5", "max-age"},
      {"max-age= 60", "max-age"},
      {"max-age=4294967296", "max-age"},
  };
  for (const auto& one : cases) {
    const auto got = ask({one.field});
    EXPECT_FALSE(got.policy) << one.field;
    EXPECT_NE(got.refused.find(": " + one.named + " "), std::string::npos) << one.field << ": " << got.refused;
  }
}

TEST(ServeCacheControl, RepeatsNothingThatIsNotAToken) {
  for (const std::string field : {"max-age =60", "=60", "a b", "<b>", "no-store; max-age=60", "\"no-store\"", "caf\xc3\xa9"}) {
    const auto got = ask({field});
    EXPECT_FALSE(got.policy) << field;
    EXPECT_EQ(got.refused, "Cache-Control: it is not a list of directives (RFC 9111 5.2)") << field;
  }
}

TEST(ServeCacheControl, BoundsItsLinesTogether) {
  // The operator's bound, as nginx's large_client_header_buffers, 8 KiB by default.
  EXPECT_EQ(header_line_default_bytes, 8192u);
  for (const std::size_t bound : {std::size_t{100}, header_line_default_bytes, std::size_t{20000}}) {
    SCOPED_TRACE(bound);
    const std::string half(bound / 2 - 1, ' ');
    EXPECT_EQ(ask({half, half}, bound), AskedCache{});
    EXPECT_EQ(ask({half, half + " "}, bound).refused, "Cache-Control: it is too long");
    EXPECT_EQ(ask({std::string(bound + 1, ',')}, bound).refused, "Cache-Control: it is too long");
  }
}

TEST(ServeCacheControl, WritesWhatItReads) {
  EXPECT_EQ(cache_control({}), "");
  EXPECT_EQ(cache_control({.inherit = true}), "");
  const CachePolicy all{.no_store = true, .no_cache = true, .immutable = true, .max_age = 5};
  EXPECT_EQ(cache_control(all), "no-store, no-cache, immutable, max-age=5");
  EXPECT_EQ(ask({cache_control(all)}), of(all));
}
