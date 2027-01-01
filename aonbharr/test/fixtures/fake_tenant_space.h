//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The tenants' merged space in memory, answered by posts. `before_write` runs before a write lands, so that
// a test puts another node's write exactly there, and `before_version` before a version is told;
// `lose_writes` answers that the end is not known, and `lands_unknown` so answers a write that lands here.
// `holders` answers `held` of `sought`, or not at all while `unheld`. An entry's versions are counted from 1, each value it is
// found to hold when the space is asked anything being the next. Used from one thread.

#include <boost/asio/post.hpp>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant_space.h"

namespace aonbharr::fixtures {

class FakeTenantSpace final : public names::TenantSpace {
 public:
  void read(std::chrono::milliseconds, boost::asio::any_io_executor executor, std::function<void(names::EntriesRead)> done) override {
    count();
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
    count();
    if (before_write) before_write();
    count();
    names::EntriesWritten out;
    out.written = !lose_writes && !lands_unknown;
    if (!lose_writes)
      for (const auto& [key, value] : wanted) entries.insert_or_assign(key, value);
    if (!out.written) {
      out.why = "past its deadline";
    } else {
      out.held = held;
      out.sought = sought;
      out.unseen = unseen;
    }
    writes.push_back(std::move(wanted));
    auto tell = [executor, done = std::move(done), out = std::move(out)] { boost::asio::post(executor, [done, out] { done(out); }); };
    if (!hold_writes) return tell();
    _held.push_back(std::move(tell));
  }
  // Answers the writes that landed while `hold_writes`, and holds no more.
  void release() {
    hold_writes = false;
    for (const auto& tell : std::exchange(_held, {})) tell();
  }

  void holders(std::vector<std::string> keys, std::chrono::milliseconds, boost::asio::any_io_executor executor,
               std::function<void(names::EntriesHeld)> done) override {
    count();
    names::EntriesHeld out;
    out.answered = !unheld;
    if (unheld) {
      out.why = "no member answered in time";
    } else {
      out.held = held;
      out.sought = sought;
      out.unseen = unseen;
    }
    holders_asked.push_back(std::move(keys));
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
  }

  void version(std::string key, std::chrono::milliseconds, boost::asio::any_io_executor executor, std::function<void(names::EntryVersioned)> done) override {
    if (before_version) before_version(key);
    count();
    names::EntryVersioned out;
    out.answered = true;
    if (const auto it = entries.find(key); it != entries.end()) {
      out.value = it->second;
      out.version = {static_cast<uint8_t>(versions.at(key).size())};
    }
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
  }

  void seen(std::vector<names::EntryAsked> asked, std::chrono::milliseconds, boost::asio::any_io_executor executor,
            std::function<void(names::EntriesSeen)> done) override {
    count();
    names::EntriesSeen out;
    out.answered = !unlooked;
    if (unlooked) out.why = "nothing here to read";
    for (const auto& one : asked) {
      const std::size_t had = versions[one.key].size();
      const std::size_t named = one.version.at(0);
      using enum names::EntrySeen;
      out.seen.push_back(had == 0 ? cannot_say : named > had ? not_seen : named == had ? stands : moved_on);
    }
    if (after_seen) after_seen();
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
  }

  names::TenantEntries entries;
  std::size_t held = 3;
  std::size_t sought = 3;
  std::vector<std::string> unseen;
  bool unreadable = false;
  bool unlooked = false;  // `seen` cannot be answered
  bool lose_writes = false;
  bool lands_unknown = false;  // a write lands here, and its end is not learnt
  bool unheld = false;         // `holders` is not answered
  bool hold_writes = false;    // a write lands and is answered at release()
  std::function<void()> before_write;
  std::function<void(const std::string& key)> before_version;
  std::function<void()> after_seen;
  std::vector<names::TenantEntries> writes;                         // as asked, in order
  std::vector<std::vector<std::string>> holders_asked;              // as asked, in order
  std::map<std::string, std::vector<dannan::net::Bytes>> versions;  // the values each entry has had

 private:
  void count() {
    for (const auto& [key, value] : entries)
      if (auto& had = versions[key]; had.empty() || had.back() != value) had.push_back(value);
  }

  std::vector<std::function<void()>> _held;
};

}  // namespace aonbharr::fixtures
