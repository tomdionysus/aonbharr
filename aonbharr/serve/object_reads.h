//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The reads of a file's bytes, as what serves them sees the store. An object that is not read is one of
// three things to a client, and the cluster design (5, answers to a read) keeps them apart: its copies
// are out of reach now, nobody holds it any more, or the store settled nothing in time. Only the second
// is final, so only the store may say it: "not held by those who answered" is out of reach, as a member
// that is away may hold it.
//
// StoreReads is the adapter over Dagda. The Dagda it is built on has no answer for an object that is named
// and gone, so it never gives that one.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>

#include "dagda/context.h"

namespace aonbharr::serve {

enum class ReadAnswer : uint8_t {
  read,                // whole, in `object`
  copies_unreachable,  // no copy in reach now
  named_and_gone,      // no holder is left: final
  unavailable,         // not settled now; `why` says what stopped it
};

struct ObjectRead {
  ReadAnswer answer = ReadAnswer::unavailable;
  dagda::store::ObjectData object;  // there when `answer` is read, and only then
  std::string why;                  // for the log
};

class ObjectReads {
 public:
  virtual ~ObjectReads() = default;
  // Reads the object whole within `deadline`, over 0. `done` is posted to `executor` exactly once. Any
  // thread; waits on nothing.
  virtual void read(const dagda::store::ObjectId& id, std::chrono::milliseconds deadline, boost::asio::any_io_executor executor,
                    std::function<void(ObjectRead)> done) = 0;
};

// The store's own reads. `store` outlives it, and it may go while a read is out.
class StoreReads final : public ObjectReads {
 public:
  explicit StoreReads(dagda::Context& store) : _store(store) {}
  void read(const dagda::store::ObjectId& id, std::chrono::milliseconds deadline, boost::asio::any_io_executor executor,
            std::function<void(ObjectRead)> done) override;

 private:
  dagda::Context& _store;
};

}  // namespace aonbharr::serve
