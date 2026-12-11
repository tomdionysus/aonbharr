//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// How a node stops serving, in the order of the note TODO/2026-12-07-namespace-and-entries.md
// ("Operating"): the files server takes no more connections, the uploads are stopped at once after
// it, so that each one not yet committed is answered 503 and not cut off, and the downloads go on.
// When the last of them has ended the operations server stops, so /health says the node is draining
// for as long as it is.
//
// It sets no deadline of its own: a download is held to its route's, and the program leaves the
// whole drain at its own.

#include <functional>
#include <memory>

#include "aonbharr/serve/uploads.h"
#include "dannan/http/server.h"

namespace aonbharr::serve {

// `done` is posted to `operations`'s executor once both servers' connections have finished. A drain
// left behind holds neither server: when `operations` is gone by the end of `files`, nothing more is
// done and `done` is not told. Any thread; it waits for nothing.
void drain(dannan::http::Server& files, Uploads& uploads, const std::shared_ptr<dannan::http::Server>& operations, std::function<void()> done);

}  // namespace aonbharr::serve
