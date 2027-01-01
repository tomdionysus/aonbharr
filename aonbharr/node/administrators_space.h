//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The store of the administrators' records (node/administrators.h): the merged space
// `aonbharr.administrators`, read and written by what this node holds, where the later write of a key
// stands and a withdrawal's key is never removed.
//
// It has a fake and no adapter until Dagda opens a space with its kind and rule (G1); nothing in the daemon
// uses it before then.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "dannan/net/codec.h"

namespace aonbharr::node {

using AdministratorEntries = std::map<std::string, dannan::net::Bytes>;

struct AdministratorsRead {
  bool answered = false;  // else `why`
  AdministratorEntries entries;
  std::string why = {};  // for a log
};

struct AdministratorsWritten {
  bool written = false;                  // on this node at the least; else its end was not learnt: `why`
  std::size_t held = 0;                  // the members known to hold it
  std::size_t sought = 0;                // the members it was meant for
  std::vector<std::string> unseen = {};  // those of them not known to hold it, for a log
  std::string why = {};                  // for a log
};

// Thread-safe; no call waits. `done` is posted to `executor` exactly once, by `deadline`. A call made after
// another was answered is answered by what the node held then or later.
class AdministratorsSpace {
 public:
  virtual ~AdministratorsSpace() = default;
  // Every entry this node holds.
  virtual void read(std::chrono::milliseconds deadline, boost::asio::any_io_executor executor, std::function<void(AdministratorsRead)> done) = 0;
  // All of `entries` or none, each over what its key held.
  virtual void write(AdministratorEntries entries, std::chrono::milliseconds deadline, boost::asio::any_io_executor executor,
                     std::function<void(AdministratorsWritten)> done) = 0;
};

}  // namespace aonbharr::node
