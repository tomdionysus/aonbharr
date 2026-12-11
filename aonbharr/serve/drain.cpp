//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/drain.h"

#include <memory>
#include <utility>

namespace aonbharr::serve {

void drain(dannan::http::Server& files, Uploads& uploads, const std::shared_ptr<dannan::http::Server>& operations, std::function<void()> done) {
  files.stop([left = std::weak_ptr(operations), done = std::move(done)]() mutable {
    if (const auto live = left.lock()) live->stop(std::move(done));
  });
  uploads.stop();
}

}  // namespace aonbharr::serve
