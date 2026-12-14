//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The path normaliser (TODO/2026-12-07-namespace-and-entries.md, "The key: a path"): RFC 3986
// 3.3's path-absolute characters, 6.2.2.1 (upper-case escapes), 6.2.2.2 (an escape of a character
// that may stand in a segment as itself is decoded, so one resource is one key), 5.2.4 (dot-segment
// removal), and the note's refusals: no leading slash, an empty segment, a climb above the root,
// a malformed escape, a control byte, a character a path may not carry, and Dagda's tree key bound.

#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/path.h"
#include "dagda/heads/tree.h"

namespace aonbharr::names {
namespace {

TEST(NamesPath, NormalisesAsTheRfcSays) {
  const std::vector<std::pair<std::string, std::string>> cases = {
      {"/", "/"},
      {"/a", "/a"},
      {"/docs/", "/docs/"},
      {"/A/b", "/A/b"},                            // case is kept
      {"/%7Euser", "/~user"},                      // 6.2.2.2
      {"/a%2fb", "/a%2Fb"},                        // 6.2.2.1; a slash stays encoded
      {"/a%3Ab", "/a:b"},                          // may stand as itself, so one key
      {"/a%40b%21%2B", "/a@b!+"},                  // likewise
      {"/a:b@c!$&'()*+,;=", "/a:b@c!$&'()*+,;="},  // pchar and sub-delims as they are
      {"/a%20b", "/a%20b"},                        // a space stays encoded
      {"/%25", "/%25"},                            // so does a percent
      {"/caf%c3%a9", "/caf%C3%A9"},                // non-ASCII stays encoded, upper-case
      {"/a/b/c/./../../g", "/a/g"},                // 5.2.4's example
      {"/a/.", "/a/"},                             // a final dot-segment leaves the slash
      {"/a/..", "/"},
      {"/a/b/../c/", "/a/c/"},
      {"/a/%2E%2E/b", "/b"},         // an escaped dot is a dot
      {"/a/.b/..c/", "/a/.b/..c/"},  // only whole segments are dot-segments
      {"/" + std::string(4095, 'a'), "/" + std::string(4095, 'a')},
  };
  for (const auto& [input, expected] : cases) EXPECT_EQ(normalise_path(input), expected) << input;
}

TEST(NamesPath, IsIdempotent) {
  for (const std::string input : {"/a%3Ab/%7e/./c/..", "/caf%c3%a9/", "/a%2fb"}) {
    const std::string once = normalise_path(input);
    EXPECT_EQ(normalise_path(once), once) << input;
  }
}

TEST(NamesPath, RefusesWhatThePathMayNotBe) {
  const std::vector<std::string> refused = {
      "",
      "a",
      "*",   // the asterisk-form is no path
      "//",  // an empty segment
      "/a//b",
      "/a/b//",
      "/..",  // above the root
      "/a/../..",
      "/%2e%2e",
      "/a%",  // malformed escapes
      "/a%2",
      "/a%zz",
      "/a%2g",
      "/a%00",  // control bytes, encoded or not
      "/a%0A",
      "/a%7F",
      std::string("/a\0b", 4),
      "/a\tb",
      "/a b",  // characters a path may not carry
      "/a\"b",
      "/a<b",
      "/a?b",
      "/a#b",
      "/a\\b",
      "/caf\xc3\xa9",
      "/" + std::string(path_max_bytes, 'a'),  // one byte past the longest normal form
      "/" + std::string(3 * path_max_bytes, 'a'),
  };
  for (const auto& input : refused) EXPECT_THROW(normalise_path(input), BadPath) << input;
}

// The bound is on the normal form: escapes that decode count once.
TEST(NamesPath, BoundsTheNormalForm) {
  // The longest is what Dagda keys, its tree's own bound, and follows it when Dagda lifts it; a
  // request's target is bound by the operator's header line (serve::read_target).
  EXPECT_EQ(path_max_bytes, dagda::heads::TreeLimits{}.key_max_bytes);
  EXPECT_EQ(normalise_path("/" + std::string(path_max_bytes - 1, 'a')), "/" + std::string(path_max_bytes - 1, 'a'));
  std::string input = "/";
  for (int i = 0; i < 4095; ++i) input += "%7E";
  EXPECT_EQ(normalise_path(input), "/" + std::string(4095, '~'));
}

}  // namespace
}  // namespace aonbharr::names
