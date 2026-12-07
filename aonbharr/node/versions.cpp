//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/node/versions.h"

#include <stdexcept>

#include "aonbharr/version.h"
#include "dagda/version.h"
#include "dannan/version.h"

namespace aonbharr::node {

std::vector<LinkedLibrary> linked_libraries() {
  return {
      {"aonbharr", aonbharr::version, aonbharr::library_version()},
      {"dannan", dannan::kVersion, dannan::library_version()},
      {"dagda", dagda::kVersion, dagda::library_version()},
      // Dagda's own Dannan must be the one in this process.
      {"dannan under dagda", dannan::kVersion, dagda::dannan_version_built_against(), Match::same_minor},
  };
}

namespace {

// "major.minor." of a well-formed "major.minor.patch", or empty: digits only, so 0.14 never prefixes 0.140.
std::string minor_prefix(const std::string& version) {
  std::size_t dots = 0;
  std::size_t prefix = 0;
  for (std::size_t i = 0; i < version.size(); ++i) {
    if (version[i] == '.') {
      if (i == 0 || version[i - 1] == '.') return {};
      if (++dots == 2) prefix = i + 1;
    } else if (version[i] < '0' || version[i] > '9') {
      return {};
    }
  }
  if (dots != 2 || prefix == version.size()) return {};
  return version.substr(0, prefix);
}

bool agrees(const LinkedLibrary& library) {
  if (library.match == Match::exact) return library.built == library.linked;
  const auto built = minor_prefix(library.built);
  return !built.empty() && built == minor_prefix(library.linked);
}

}  // namespace

void require_linked(const std::vector<LinkedLibrary>& libraries) {
  std::string differ;
  for (const auto& library : libraries) {
    if (agrees(library)) continue;
    if (!differ.empty()) differ += "; ";
    differ += library.name + " was built against " + library.built + " and is linked as " + library.linked;
    if (library.match == Match::same_minor) differ += ", not the same minor";
  }
  if (!differ.empty()) throw std::runtime_error("the libraries are not the ones aonbharrd was built against: " + differ);
}

}  // namespace aonbharr::node
