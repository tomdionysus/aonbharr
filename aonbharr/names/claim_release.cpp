//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/claim_release.h"

#include <algorithm>
#include <boost/asio/post.hpp>
#include <map>
#include <memory>
#include <optional>
#include <utility>

namespace aonbharr::names {

namespace {

struct Reading {
  std::map<std::string, ClaimRead> claims;
  std::vector<ClaimsDue::Claim> unseen;
  std::string failed;  // empty when all of it was read
};

using Read = std::function<void(Reading)>;

// The claims, what is seen of their askings, then the entries: in that order, as for TenantClaiming.
void read_all(TenantSpace& space, ClaimKeys& keys, std::chrono::milliseconds deadline, boost::asio::any_io_executor executor, Read then) {
  keys.read(deadline, executor, [&space, deadline, executor, then = std::move(then)](ClaimsRead read) mutable {
    Reading out;
    if (!read.answered) {
      out.failed = "the claims could not be read: " + read.why;
      return then(std::move(out));
    }
    std::vector<EntryAsked> asked;
    for (auto& [key, claim] : read.held) {
      asked.push_back({identity_text(claim.identity) + "/" + claim.field, claim.version});
      out.claims.emplace(key, ClaimRead{std::move(claim)});
    }
    space.seen(std::move(asked), deadline, executor, [&space, deadline, executor, out = std::move(out), then = std::move(then)](EntriesSeen answer) mutable {
      if (!answer.answered || answer.seen.size() != out.claims.size()) {
        out.failed = "what the claims name could not be looked for: " + answer.why;
        return then(std::move(out));
      }
      std::size_t next = 0;
      for (auto& [key, claim] : out.claims) claim.seen = answer.seen[next++];
      space.read(deadline, executor, [out = std::move(out), then = std::move(then)](EntriesRead entries) mutable {
        if (entries.answered)
          out.unseen = claims_unseen(entries.entries, out.claims);
        else
          out.failed = "the tenants could not be read: " + entries.why;
        then(std::move(out));
      });
    });
  });
}

}  // namespace

ClaimRelease::ClaimRelease(TenantSpace& space, ClaimKeys& keys, std::chrono::milliseconds deadline) : _space(space), _keys(keys), _deadline(deadline) {}

void ClaimRelease::list(boost::asio::any_io_executor executor, std::function<void(ClaimsUnseen)> done) {
  read_all(_space, _keys, _deadline, executor,
           [done = std::move(done)](Reading read) { done({read.failed.empty(), std::move(read.unseen), std::move(read.failed)}); });
}

void ClaimRelease::release(std::string key, const TenantIdentity& holder, boost::asio::any_io_executor executor, std::function<void(ClaimReleased)> done) {
  read_all(_space, _keys, _deadline, executor,
           [&keys = _keys, deadline = _deadline, key = std::move(key), holder, executor, done = std::move(done)](Reading read) mutable {
             using enum ClaimReleased::Outcome;
             if (!read.failed.empty()) return done({not_known, std::move(read.failed)});
             const auto held = read.claims.find(key);
             if (held == read.claims.end()) return done({not_held, "nobody holds it"});
             if (held->second.claim.identity != holder) return done({not_held, "another tenant holds it: " + identity_text(held->second.claim.identity)});
             if (std::find(read.unseen.begin(), read.unseen.end(), ClaimsDue::Claim(key, holder)) == read.unseen.end())
               return done({not_lost, "its tenant asks for it, or what asked for it was seen here"});
             keys.decide(std::move(key), held->second.claim, std::nullopt, deadline, executor, [holder, done = std::move(done)](ClaimDecided answer) {
               if (!answer.decided) return done({not_known, std::move(answer.why)});
               if (answer.now && answer.now->identity == holder) return done({not_lost, "its tenant claimed it again meanwhile"});
               done({released, {}});
             });
           });
}

}  // namespace aonbharr::names
