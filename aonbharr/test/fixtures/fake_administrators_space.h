//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The administrators' merged space in memory, answered by posts. `before_write` runs before a write lands,
// so that a test puts another node's write exactly there; `lose_writes` answers that the end is not known.
// Used from one thread.

#include <boost/asio/post.hpp>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/node/administrators_space.h"

namespace aonbharr::fixtures {

class FakeAdministratorsSpace final : public node::AdministratorsSpace {
 public:
  void read(std::chrono::milliseconds, boost::asio::any_io_executor executor, std::function<void(node::AdministratorsRead)> done) override {
    node::AdministratorsRead out;
    out.answered = !unreadable;
    if (unreadable)
      out.why = "nothing here to read";
    else
      out.entries = entries;
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
  }

  void write(node::AdministratorEntries wanted, std::chrono::milliseconds, boost::asio::any_io_executor executor,
             std::function<void(node::AdministratorsWritten)> done) override {
    if (before_write) before_write();
    node::AdministratorsWritten out;
    out.written = !lose_writes;
    if (lose_writes) {
      out.why = "past its deadline";
    } else {
      for (const auto& [key, value] : wanted) entries.insert_or_assign(key, value);
      out.held = held;
      out.sought = sought;
      out.unseen = unseen;
    }
    writes.push_back(std::move(wanted));
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
  }

  node::AdministratorEntries entries;
  std::size_t held = 3;
  std::size_t sought = 3;
  std::vector<std::string> unseen;
  bool unreadable = false;
  bool lose_writes = false;
  std::function<void()> before_write;
  std::vector<node::AdministratorEntries> writes;  // as asked, in order
};

}  // namespace aonbharr::fixtures
