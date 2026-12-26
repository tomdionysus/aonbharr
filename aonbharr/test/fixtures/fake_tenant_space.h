//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The tenants' merged space in memory, answered by posts. `before_write` runs before a write lands, so that
// a test puts another node's write exactly there; `lose_writes` answers that the end is not known. Used
// from one thread.

#include <boost/asio/post.hpp>
#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant_writes.h"

namespace aonbharr::fixtures {

class FakeTenantSpace final : public names::TenantSpace {
 public:
  void read(std::chrono::milliseconds, boost::asio::any_io_executor executor, std::function<void(names::EntriesRead)> done) override {
    names::EntriesRead out;
    out.answered = !unreadable;
    if (unreadable)
      out.why = "nothing here to read";
    else
      out.entries = entries;
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
  }

  void write(names::TenantEntries wanted, std::chrono::milliseconds, boost::asio::any_io_executor executor,
             std::function<void(names::EntriesWritten)> done) override {
    if (before_write) before_write();
    names::EntriesWritten out;
    out.written = !lose_writes;
    if (lose_writes) {
      out.why = "past its deadline";
    } else {
      for (const auto& [key, value] : wanted) entries.insert_or_assign(key, value);
      out.held = held;
      out.sought = sought;
    }
    writes.push_back(std::move(wanted));
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
  }

  names::TenantEntries entries;
  std::size_t held = 3;
  std::size_t sought = 3;
  bool unreadable = false;
  bool lose_writes = false;
  std::function<void()> before_write;
  std::vector<names::TenantEntries> writes;  // as asked, in order
};

}  // namespace aonbharr::fixtures
