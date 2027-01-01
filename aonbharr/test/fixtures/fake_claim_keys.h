//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The claims in memory, each decided when it is asked for and answered by a post. `before` runs before a
// call is decided, so that a test puts another node's change exactly there; `lose_answers` decides and says
// it does not know, and `cut_off` decides nothing. Used from one thread.

#include <algorithm>
#include <boost/asio/post.hpp>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant_claiming.h"

namespace aonbharr::fixtures {

class FakeClaimKeys final : public names::ClaimKeys {
 public:
  void read(std::chrono::milliseconds, boost::asio::any_io_executor executor, std::function<void(names::ClaimsRead)> done) override {
    ++reads;
    names::ClaimsRead out;
    out.answered = !unreadable;
    if (unreadable)
      out.why = "nothing here to read";
    else
      out.held = held;
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
  }

  void decide(std::string key, std::optional<names::ClaimRecord> was, std::optional<names::ClaimRecord> wanted, std::chrono::milliseconds,
              boost::asio::any_io_executor executor, std::function<void(names::ClaimDecided)> done) override {
    asked.push_back(key);
    most_out = std::max(most_out, ++_out);
    if (before) before(key);
    names::ClaimDecided out;
    if (!cut_off && at(key) == was) {
      held.erase(key);
      if (wanted) held.emplace(key, *wanted);
    }
    out.decided = !cut_off && !lose_answers;
    if (out.decided)
      out.now = at(key);
    else
      out.why = cut_off ? "no majority" : "cut off in the round";
    boost::asio::post(executor, [this, done = std::move(done), out = std::move(out)]() mutable {
      --_out;
      done(std::move(out));
    });
  }

  // A claim by the first version of `field`, as FakeTenantSpace counts them.
  void hold(const std::string& key, const names::TenantIdentity& identity, std::string field = "made", uint8_t version = 1) {
    held.insert_or_assign(key, names::ClaimRecord{identity, std::move(field), {version}});
  }
  std::map<std::string, names::TenantIdentity> holders() const {
    std::map<std::string, names::TenantIdentity> out;
    for (const auto& [key, claim] : held) out.emplace(key, claim.identity);
    return out;
  }

  std::map<std::string, names::ClaimRecord> held;
  bool cut_off = false;
  bool unreadable = false;
  bool lose_answers = false;
  std::function<void(const std::string& key)> before;
  std::size_t reads = 0;
  std::vector<std::string> asked;  // the key of every decide, in order
  std::size_t most_out = 0;        // the most calls that were unanswered at one time

 private:
  std::optional<names::ClaimRecord> at(const std::string& key) const {
    const auto it = held.find(key);
    return it == held.end() ? std::nullopt : std::optional(it->second);
  }

  std::size_t _out = 0;
};

}  // namespace aonbharr::fixtures
