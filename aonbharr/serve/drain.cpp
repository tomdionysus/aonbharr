//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/drain.h"

#include <utility>

namespace aonbharr::serve {

void drain(dannan::http::Server& files, Uploads& uploads, dannan::http::Server& operations, std::function<void()> done) {
  files.stop([&operations, done = std::move(done)]() mutable { operations.stop(std::move(done)); });
  uploads.stop();
}

}  // namespace aonbharr::serve
