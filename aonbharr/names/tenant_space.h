//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The store of the tenants' entries (names/tenant_fields.h): one merged space, read and written by what this
// node holds. A claim names the entry that asked for it (names/claim_record.h), so the space also says which
// version of an entry stands here and whether one named elsewhere has been seen.
//
// Dagda's merged spaces do not say yet how many members hold a write, or entries already held, so it has a
// fake and no adapter, and nothing in the daemon uses it until they do.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "aonbharr/names/claim_record.h"
#include "aonbharr/names/tenant_fields.h"

namespace aonbharr::names {

struct EntriesRead {
  bool answered = false;  // else `why`
  TenantEntries entries;
  std::string why = {};  // for a log
};

struct EntriesWritten {
  bool written = false;                  // on this node at the least; else its end was not learnt: `why`
  std::size_t held = 0;                  // the members known to hold it
  std::size_t sought = 0;                // the members it was meant for
  std::vector<std::string> unseen = {};  // those of them not known to hold it, for a log
  std::string why = {};                  // for a log
};

struct EntriesHeld {
  bool answered = false;                 // else `why`
  std::size_t held = 0;                  // the members known to hold all of them as this node does, or later
  std::size_t sought = 0;                // the members they are meant for: at least 1
  std::vector<std::string> unseen = {};  // those of them not known to hold all of them, for a log
  std::string why = {};                  // for a log
};

struct EntryVersioned {
  bool answered = false;                    // else `why`: a version too long to name included
  std::optional<dannan::net::Bytes> value;  // what the entry holds, and `version` names just that
  dannan::net::Bytes version = {};
  std::string why = {};  // for a log
};

struct EntryAsked {
  std::string key;
  dannan::net::Bytes version;
};

struct EntriesSeen {
  bool answered = false;        // else `why`
  std::vector<EntrySeen> seen;  // one for each asked, in order
  std::string why = {};         // for a log
};

// Thread-safe; no call waits. `done` is posted to `executor` exactly once, by `deadline`. A call made after
// another was answered is answered by what the node held then or later.
class TenantSpace {
 public:
  virtual ~TenantSpace() = default;
  // Every entry this node holds.
  virtual void read(std::chrono::milliseconds deadline, boost::asio::any_io_executor executor, std::function<void(EntriesRead)> done) = 0;
  // All of `entries` or none, each over what its key held.
  virtual void write(TenantEntries entries, std::chrono::milliseconds deadline, boost::asio::any_io_executor executor,
                     std::function<void(EntriesWritten)> done) = 0;
  // How many members hold every one of `keys` as this node holds it, or later, of how many should; this node
  // is counted where it holds them. Answered per member, never per key: two keys each on 2 of 3 members may
  // be held together by one. Never 0 of 0. Nothing is written or stamped again.
  virtual void holders(std::vector<std::string> keys, std::chrono::milliseconds deadline, boost::asio::any_io_executor executor,
                       std::function<void(EntriesHeld)> done) = 0;
  virtual void version(std::string key, std::chrono::milliseconds deadline, boost::asio::any_io_executor executor,
                       std::function<void(EntryVersioned)> done) = 0;
  // What this node's copy says of each; no other member is asked.
  virtual void seen(std::vector<EntryAsked> asked, std::chrono::milliseconds deadline, boost::asio::any_io_executor executor,
                    std::function<void(EntriesSeen)> done) = 0;
};

}  // namespace aonbharr::names
