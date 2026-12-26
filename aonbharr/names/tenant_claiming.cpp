//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_claiming.h"

#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <deque>
#include <memory>
#include <set>
#include <stdexcept>
#include <utility>

namespace aonbharr::names {

namespace {

// One settling. Its answers come on its strand, as several calls are out at once.
class Settling : public std::enable_shared_from_this<Settling> {
 public:
  Settling(TenantSpace& space, ClaimKeys& keys, TenantClaimingOptions options, std::optional<TenantIdentity> only, boost::asio::any_io_executor executor,
           std::function<void(ClaimsSettled)> done)
      : _space(space),
        _keys(keys),
        _options(options),
        _only(only),
        _executor(std::move(executor)),
        _strand(boost::asio::make_strand(_executor)),
        _done(std::move(done)) {}

  void begin() {
    _keys.read(_options.deadline, _strand, [self = shared_from_this()](ClaimsRead read) { self->on_claims(std::move(read)); });
  }

 private:
  struct Call {
    std::string key;
    TenantIdentity identity;
    bool takes = false;  // or claims again; else gives up
  };

  bool ours(const TenantIdentity& identity) const { return !_only || *_only == identity; }

  void failed(std::string why) {
    _settled.again = true;
    _settled.why.push_back(std::move(why));
  }

  // A reading that failed says nothing of any claim, so each wanted is asked for as if it were free.
  void on_claims(ClaimsRead read) {
    if (!read.answered) failed("the claims could not be read: " + read.why);
    std::vector<EntryAsked> asked;
    std::vector<std::string> keys;
    for (auto& [key, claim] : read.held) {
      if (ours(claim.identity)) {
        asked.push_back({identity_text(claim.identity) + "/" + claim.field, claim.version});
        keys.push_back(key);
      }
      _claims.emplace(key, ClaimRead{std::move(claim)});
    }
    if (asked.empty()) return read_entries();
    _space.seen(std::move(asked), _options.deadline, _strand, [self = shared_from_this(), keys = std::move(keys)](EntriesSeen answer) {
      if (!answer.answered || answer.seen.size() != keys.size())
        self->failed("what the claims name could not be looked for: " + answer.why);
      else
        for (std::size_t i = 0; i < keys.size(); ++i) self->_claims.at(keys[i]).seen = answer.seen[i];
      self->read_entries();
    });
  }

  // After the look at the versions, never before it: entries older than what was seen would show a name taken
  // back as one given up.
  void read_entries() {
    _space.read(_options.deadline, _strand, [self = shared_from_this()](EntriesRead read) {
      if (!read.answered) {
        self->failed("the tenants could not be read: " + read.why);
        return self->finish();
      }
      self->_entries = std::move(read.entries);
      self->next_round();
    });
  }

  void next_round() {
    const auto due = claims_due(_entries, _claims);
    const auto add = [&](const std::vector<ClaimsDue::Claim>& claims, bool takes) {
      for (const auto& claim : claims)
        if (ours(claim.second) && _tried.insert(claim).second) _calls.push_back({claim.first, claim.second, takes});
    };
    add(due.rewrite, true);
    add(due.take, true);
    add(due.give_up, false);
    if (!_calls.empty()) return go_on();
    if (_only) tell_states(due);
    finish();
  }

  void go_on() {
    while (_out < _options.at_once && !_calls.empty()) {
      const auto call = std::move(_calls.front());
      _calls.pop_front();
      ++_out;
      if (call.takes)
        ask(call);
      else
        decide(call.key, std::nullopt);
    }
    if (_out == 0) next_round();
  }

  void ask(const Call& call) {
    const auto field = asking_field(call.identity, _entries, call.key);
    const auto entry = identity_text(call.identity) + "/" + field;
    _space.version(entry, _options.deadline, _strand, [self = shared_from_this(), call, field, entry](EntryVersioned answer) {
      if (answer.answered && answer.value == self->_entries.at(entry))
        return self->decide(call.key, ClaimRecord{call.identity, field, std::move(answer.version)});
      self->failed(call.key + ": " + (answer.answered ? "what asks for it was written meanwhile" : answer.why));
      --self->_out;
      self->go_on();
    });
  }

  void decide(const std::string& key, std::optional<ClaimRecord> wanted) {
    const auto held = _claims.find(key);
    const auto was = held == _claims.end() ? std::nullopt : std::optional(held->second.claim);
    _keys.decide(key, was, wanted, _options.deadline, _strand, [self = shared_from_this(), key, wanted](ClaimDecided answer) {
      if (!answer.decided)
        self->failed(key + ": " + answer.why);
      else if (!answer.now)
        self->_claims.erase(key);
      else
        self->_claims[key] = {*answer.now, answer.now == wanted ? EntrySeen::stands : EntrySeen::cannot_say};
      --self->_out;
      self->go_on();
    });
  }

  void tell_states(const ClaimsDue& due) {
    auto here = tenants_of(_entries);
    std::optional<NamedTenant> wanted;
    if (const auto tenant = here.tenants.find(*_only); tenant != here.tenants.end()) wanted = std::move(tenant->second);
    std::map<std::string, TenantIdentity> holders;
    for (const auto& [key, read] : _claims) holders.emplace(key, read.claim.identity);
    auto standing = claims_of(*_only, wanted, holders);
    _settled.states = std::move(standing.states);
    _settled.kept = std::move(standing.unwanted);
    for (const auto& [key, identity] : due.rewrite)
      if (identity == *_only) _settled.states[key] = ClaimState::waiting;
  }

  void finish() {
    boost::asio::post(_executor, [done = std::move(_done), settled = std::move(_settled)]() mutable { done(std::move(settled)); });
  }

  TenantSpace& _space;
  ClaimKeys& _keys;
  const TenantClaimingOptions _options;
  const std::optional<TenantIdentity> _only;
  const boost::asio::any_io_executor _executor;
  const boost::asio::any_io_executor _strand;
  std::function<void(ClaimsSettled)> _done;
  std::map<std::string, ClaimRead> _claims;  // as read, and then as decided
  TenantEntries _entries;
  std::set<ClaimsDue::Claim> _tried;
  std::deque<Call> _calls;  // to make
  std::size_t _out = 0;
  ClaimsSettled _settled;
};

}  // namespace

TenantClaiming::TenantClaiming(TenantSpace& space, ClaimKeys& keys, TenantClaimingOptions options) : _space(space), _keys(keys), _options(options) {
  if (_options.at_once == 0) throw std::invalid_argument("claims are settled at least one at a time");
}

void TenantClaiming::settle(const TenantIdentity& identity, boost::asio::any_io_executor executor, std::function<void(ClaimsSettled)> done) {
  std::make_shared<Settling>(_space, _keys, _options, identity, std::move(executor), std::move(done))->begin();
}

void TenantClaiming::settle_all(boost::asio::any_io_executor executor, std::function<void(ClaimsSettled)> done) {
  std::make_shared<Settling>(_space, _keys, _options, std::nullopt, std::move(executor), std::move(done))->begin();
}

}  // namespace aonbharr::names
