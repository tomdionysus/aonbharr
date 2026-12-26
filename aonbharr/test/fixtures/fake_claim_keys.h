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
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant_claiming.h"

namespace aonbharr::fixtures {

class FakeClaimKeys final : public names::ClaimKeys {
 public:
  void read(std::vector<std::string> keys, std::chrono::milliseconds, boost::asio::any_io_executor executor,
            std::function<void(names::ClaimsRead)> done) override {
    names::ClaimsRead out;
    out.answered = !unreadable;
    if (unreadable) out.why = "nothing here to read";
    for (const auto& key : keys)
      if (const auto it = held.find(key); !unreadable && it != held.end()) out.held.insert(*it);
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
  }

  void take(std::string key, names::TenantIdentity identity, std::chrono::milliseconds, boost::asio::any_io_executor executor,
            std::function<void(names::ClaimDecided)> done) override {
    decide(key, executor, std::move(done), [&] { held.emplace(key, identity); });
  }

  void give_up(std::string key, names::TenantIdentity identity, std::chrono::milliseconds, boost::asio::any_io_executor executor,
               std::function<void(names::ClaimDecided)> done) override {
    decide(key, executor, std::move(done), [&] {
      if (const auto it = held.find(key); it != held.end() && it->second == identity) held.erase(it);
    });
  }

  std::map<std::string, names::TenantIdentity> held;
  bool cut_off = false;
  bool unreadable = false;
  bool lose_answers = false;
  std::function<void(const std::string& key)> before;
  std::vector<std::string> asked;  // the keys of every take and give_up, in order
  std::size_t most_out = 0;        // the most calls that were unanswered at one time

 private:
  void decide(const std::string& key, const boost::asio::any_io_executor& executor, std::function<void(names::ClaimDecided)> done,
              const std::function<void()>& make) {
    asked.push_back(key);
    most_out = std::max(most_out, ++_out);
    if (before) before(key);
    names::ClaimDecided out;
    if (!cut_off) make();
    out.decided = !cut_off && !lose_answers;
    if (!out.decided) out.why = cut_off ? "no majority" : "cut off in the round";
    if (const auto it = held.find(key); out.decided && it != held.end()) out.holder = it->second;
    boost::asio::post(executor, [this, done = std::move(done), out = std::move(out)]() mutable {
      --_out;
      done(std::move(out));
    });
  }

  std::size_t _out = 0;
};

}  // namespace aonbharr::fixtures
