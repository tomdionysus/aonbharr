//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/object_reads.h"

#include <utility>

namespace aonbharr::serve {

namespace {

ObjectRead read_of(dagda::store::ReadResult got) {
  using dagda::store::ReadEnd;
  switch (got.end) {
    case ReadEnd::served:
      if (!got.object) break;
      return {ReadAnswer::read, std::move(got.object), {}};
    case ReadEnd::not_found:
      return {ReadAnswer::copies_unreachable, nullptr, "no node present holds it"};
    case ReadEnd::timed_out:
      return {ReadAnswer::unavailable, nullptr, "the deadline passed"};
    case ReadEnd::cancelled:
    case ReadEnd::unavailable:
      break;
  }
  return {ReadAnswer::unavailable, nullptr, "the store could not answer"};
}

}  // namespace

void StoreReads::read(const dagda::store::ObjectId& id, std::chrono::milliseconds deadline, boost::asio::any_io_executor executor,
                      std::function<void(ObjectRead)> done) {
  _store.objects().read(id, {}, deadline, std::move(executor), [done = std::move(done)](dagda::store::ReadResult got) { done(read_of(std::move(got))); });
}

}  // namespace aonbharr::serve
