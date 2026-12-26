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

struct Gathered {
  bool answered = false;                    // the entries were read
  std::map<std::string, ClaimRead> claims;  // as far as they could be read
  TenantEntries entries;
  std::vector<std::string> why;  // one for each reading that failed
};

// The claims, what each names, then the entries. `only`: what the claims of that tenant alone name. Its answers
// come on `strand`, `done` among them.
class Gathering : public std::enable_shared_from_this<Gathering> {
 public:
  Gathering(TenantSpace& space, ClaimKeys& keys, std::chrono::milliseconds deadline, std::optional<TenantIdentity> only, boost::asio::any_io_executor strand,
            std::function<void(Gathered)> done)
      : _space(space), _keys(keys), _deadline(deadline), _only(only), _strand(std::move(strand)), _done(std::move(done)) {}

  void begin() {
    _keys.read(_deadline, _strand, [self = shared_from_this()](ClaimsRead read) { self->on_claims(std::move(read)); });
  }

 private:
  // A reading that failed says nothing of any claim, so each is as if it were free.
  void on_claims(ClaimsRead read) {
    if (!read.answered) _out.why.push_back("the claims could not be read: " + read.why);
    std::vector<EntryAsked> asked;
    std::vector<std::string> keys;
    for (auto& [key, claim] : read.held) {
      if (!_only || *_only == claim.identity) {
        asked.push_back({identity_text(claim.identity) + "/" + claim.field, claim.version});
        keys.push_back(key);
      }
      _out.claims.emplace(key, ClaimRead{std::move(claim)});
    }
    if (asked.empty()) return read_entries();
    _space.seen(std::move(asked), _deadline, _strand, [self = shared_from_this(), keys = std::move(keys)](EntriesSeen answer) {
      if (!answer.answered || answer.seen.size() != keys.size())
        self->_out.why.push_back("what the claims name could not be looked for: " + answer.why);
      else
        for (std::size_t i = 0; i < keys.size(); ++i) self->_out.claims.at(keys[i]).seen = answer.seen[i];
      self->read_entries();
    });
  }

  // After the look at the versions, never before it: entries older than what was seen would show a name taken
  // back as one given up.
  void read_entries() {
    _space.read(_deadline, _strand, [self = shared_from_this()](EntriesRead read) {
      self->_out.answered = read.answered;
      if (!read.answered) self->_out.why.push_back("the tenants could not be read: " + read.why);
      self->_out.entries = std::move(read.entries);
      self->_done(std::move(self->_out));
    });
  }

  TenantSpace& _space;
  ClaimKeys& _keys;
  const std::chrono::milliseconds _deadline;
  const std::optional<TenantIdentity> _only;
  const boost::asio::any_io_executor _strand;
  const std::function<void(Gathered)> _done;
  Gathered _out;
};

std::map<std::string, TenantIdentity> holders_of(const std::map<std::string, ClaimRead>& claims) {
  std::map<std::string, TenantIdentity> out;
  for (const auto& [key, read] : claims) out.emplace(key, read.claim.identity);
  return out;
}

// Where the claims of one tenant stand; `wanted` is nothing for one that is not here. One it has by an entry
// since written over is waiting.
ClaimsStanding standing_of(const TenantIdentity& identity, const std::optional<NamedTenant>& wanted, const std::map<std::string, TenantIdentity>& holders,
                           const ClaimsDue& due) {
  auto out = claims_of(identity, wanted, holders);
  for (const auto& [key, holder] : due.rewrite)
    if (holder == identity) out.states[key] = ClaimState::waiting;
  return out;
}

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
    std::make_shared<Gathering>(_space, _keys, _options.deadline, _only, _strand, [self = shared_from_this()](Gathered read) {
      self->_settled.again = !read.why.empty();
      self->_settled.why = std::move(read.why);
      if (!read.answered) return self->finish();
      self->_claims = std::move(read.claims);
      self->_entries = std::move(read.entries);
      self->next_round();
    })->begin();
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
    auto standing = standing_of(*_only, wanted, holders_of(_claims), due);
    _settled.states = std::move(standing.states);
    _settled.kept = std::move(standing.unwanted);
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

void TenantClaiming::look(std::optional<TenantIdentity> only, boost::asio::any_io_executor executor, std::function<void(TenantsStanding)> done) {
  const boost::asio::any_io_executor strand = boost::asio::make_strand(executor);
  std::make_shared<Gathering>(_space, _keys, _options.deadline, only, strand, [only, executor, done = std::move(done)](Gathered read) {
    TenantsStanding out;
    out.answered = read.answered;
    out.why = std::move(read.why);
    if (read.answered) {
      out.here = tenants_of(read.entries);
      const auto due = claims_due(read.entries, read.claims);
      const auto holders = holders_of(read.claims);
      for (const auto& [identity, tenant] : out.here.tenants)
        if (!only || *only == identity) out.states.emplace(identity, standing_of(identity, tenant, holders, due).states);
    }
    boost::asio::post(executor, [done, out = std::move(out)]() mutable { done(std::move(out)); });
  })->begin();
}

}  // namespace aonbharr::names
