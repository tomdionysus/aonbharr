//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The libraries a node runs on, checked before it starts. Contracts are versioned and a mismatch is
// refused: each library says the version it was compiled as, and the headers aonbharrd was built
// against say theirs; a node whose two differ for any library (a libdannan replaced under it, say)
// does not start, and says which library and both versions. The one row that is not exact is the
// Dannan Dagda was built against: Dagda's package takes any patch of one Dannan minor, as Dannan
// keeps its ABI within a minor, so that row needs only the running Dannan's major and minor.

#include <string>
#include <vector>

namespace aonbharr::node {

// How a library's two versions must agree.
enum class Match { exact, same_minor };

// One library as the node finds it.
struct LinkedLibrary {
  // "aonbharr", "dannan", "dagda", or "dannan under dagda" (the Dannan Dagda was built against).
  std::string name;
  // The version its headers gave at build time.
  std::string built;
  // The version the library linked at run time says it is.
  std::string linked;
  Match match = Match::exact;
};

// The libraries aonbharrd runs on, as this build finds them: Aonbharr's own, Dannan's and Dagda's.
std::vector<LinkedLibrary> linked_libraries();

// Refuses a node whose libraries are not the ones it was built against.
// Throws std::runtime_error naming every library that differs, with both versions.
void require_linked(const std::vector<LinkedLibrary>& libraries);

}  // namespace aonbharr::node
