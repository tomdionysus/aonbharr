//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The version rule (CLAUDE.md, "Branches and tags"): the tag, project(aonbharr VERSION) and
// `aonbharrd --version` are one number, kept in step by the generated header, and the library
// says the same number its header does.

#include "aonbharr/version.h"

#include <gtest/gtest.h>

#include <string>

TEST(Version, TheNumberIsItsThreeParts) {
  const std::string expected =
      std::to_string(aonbharr::version_major) + "." + std::to_string(aonbharr::version_minor) + "." + std::to_string(aonbharr::version_patch);
  EXPECT_EQ(std::string(aonbharr::version), expected);
}

TEST(Version, TheLibrarySaysWhatItsHeaderSays) { EXPECT_EQ(std::string(aonbharr::library_version()), std::string(aonbharr::version)); }
