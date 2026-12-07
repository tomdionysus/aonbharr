//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// Contracts are versioned and a mismatch is refused (CLAUDE.md, "Style"): a node whose linked
// Aonbharr, Dannan or Dagda is not the version its headers say, or whose Dagda was built against
// another Dannan, does not start, and the refusal names every library that differs with both of
// its versions.

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>

#include "aonbharr/node/versions.h"

namespace aonbharr::node {
namespace {

TEST(NodeVersions, ThisBuildIsTheOneItsHeadersSay) {
  const auto libraries = linked_libraries();
  ASSERT_EQ(libraries.size(), 4u);
  for (const auto& library : libraries) {
    if (library.match == Match::exact) {
      EXPECT_EQ(library.built, library.linked) << library.name;
    }
  }
  EXPECT_NO_THROW(require_linked(libraries));
}

TEST(NodeVersions, AMismatchIsRefusedNamingEveryLibraryAndBothVersions) {
  const std::vector<LinkedLibrary> libraries{{"aonbharr", "0.1.0", "0.1.0"}, {"dannan", "0.14.1", "0.14.2"}, {"dagda", "0.7.1", "0.8.0"}};
  try {
    require_linked(libraries);
    FAIL() << "a mismatch was accepted";
  } catch (const std::runtime_error& error) {
    const std::string what = error.what();
    EXPECT_NE(what.find("dannan was built against 0.14.1 and is linked as 0.14.2"), std::string::npos) << what;
    EXPECT_NE(what.find("dagda was built against 0.7.1 and is linked as 0.8.0"), std::string::npos) << what;
    EXPECT_EQ(what.find("aonbharr was built"), std::string::npos) << what;
  }
}

// Dagda's packaged Dannan is any patch of one minor (libdagda-dev's dependency, Dannan's ABI
// promise): the Dannan under Dagda need only share the running Dannan's minor (Tom, 2026-12-07).
TEST(NodeVersions, TheDannanUnderDagdaNeedsOnlyTheSameMinor) {
  for (const auto& library : linked_libraries()) {
    EXPECT_EQ(library.match, library.name == "dannan under dagda" ? Match::same_minor : Match::exact) << library.name;
  }
  EXPECT_NO_THROW(require_linked({{"dannan under dagda", "0.14.1", "0.14.0", Match::same_minor}}));
  EXPECT_NO_THROW(require_linked({{"dannan under dagda", "0.14.0", "0.14.12", Match::same_minor}}));
  for (const auto& linked : {"0.13.9", "0.15.0", "1.14.1", "0.1", "0.140.1", ""}) {
    try {
      require_linked({{"dannan under dagda", "0.14.1", linked, Match::same_minor}});
      FAIL() << "accepted " << linked;
    } catch (const std::runtime_error& error) {
      const std::string what = error.what();
      EXPECT_NE(what.find(std::string("dannan under dagda was built against 0.14.1 and is linked as ") + linked + ", not the same minor"), std::string::npos)
          << what;
    }
  }
  // An exact row stays exact across a patch.
  EXPECT_THROW(require_linked({{"dannan", "0.14.1", "0.14.0"}}), std::runtime_error);
}

TEST(NodeVersions, NoLibrariesAreNoMismatch) { EXPECT_NO_THROW(require_linked({})); }

}  // namespace
}  // namespace aonbharr::node
