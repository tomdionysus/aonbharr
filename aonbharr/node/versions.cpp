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
      {"dannan under dagda", dannan::kVersion, dagda::dannan_version_built_against()},
  };
}

void require_linked(const std::vector<LinkedLibrary>& libraries) {
  std::string differ;
  for (const auto& library : libraries) {
    if (library.built == library.linked) continue;
    if (!differ.empty()) differ += "; ";
    differ += library.name + " was built against " + library.built + " and is linked as " + library.linked;
  }
  if (!differ.empty()) throw std::runtime_error("the libraries are not the ones aonbharrd was built against: " + differ);
}

}  // namespace aonbharr::node
