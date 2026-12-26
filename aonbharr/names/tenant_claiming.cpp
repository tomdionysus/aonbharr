//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_claiming.h"

#include <algorithm>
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
  Settling(ClaimKeys& keys, TenantClaimingOptions options, const TenantIdentity& identity, std::optional<NamedTenant> wanted, std::set<std::string> asked_for,
           boost::asio::any_io_executor executor, std::function<void(ClaimsSettled)> done)
      : _keys(keys),
        _options(options),
        _identity(identity),
        _wanted(std::move(wanted)),
        _asked_for(std::move(asked_for)),
        _executor(std::move(executor)),
        _strand(boost::asio::make_strand(_executor)),
        _done(std::move(done)) {}

  void begin(const std::vector<std::string>& dropped) {
    auto standing = claims_of(_identity, _wanted, {});
    _settled.states = std::move(standing.states);
    for (const auto& key : dropped)
      if (!_settled.states.contains(key)) _settled.kept.push_back(key);
    std::sort(_settled.kept.begin(), _settled.kept.end());
    _settled.kept.erase(std::unique(_settled.kept.begin(), _settled.kept.end()), _settled.kept.end());

    auto asked = std::move(standing.to_take);
    asked.insert(asked.end(), _settled.kept.begin(), _settled.kept.end());
    if (asked.empty()) return finish();
    _keys.read(std::move(asked), _options.deadline, _strand, [self = shared_from_this()](ClaimsRead read) { self->on_read(std::move(read)); });
  }

 private:
  struct Call {
    std::string key;
    bool takes = false;
  };

  // A reading that failed says nothing of any claim, so each is asked for as if it were free.
  void on_read(ClaimsRead read) {
    if (!read.answered) _settled.why.push_back("the claims could not be read: " + read.why);
    auto standing = claims_of(_identity, _wanted, read.held);
    _settled.states = std::move(standing.states);
    for (auto& key : standing.to_take) _calls.push_back({std::move(key), true});
    if (read.answered) _settled.kept = std::move(standing.unwanted);
    for (const auto& key : _settled.kept) (waits_for_the_new_name(key) ? _old_names : _calls).push_back({key, false});
    go_on();
  }

  bool waits_for_the_new_name(const std::string& key) const {
    return _wanted && key.starts_with(name_key("")) && !_asked_for.contains(key) && _settled.states.at(name_key(_wanted->name)) != ClaimState::confirmed;
  }

  void go_on() {
    while (_out < _options.at_once && !_calls.empty()) {
      auto call = std::move(_calls.front());
      _calls.pop_front();
      ++_out;
      auto answered = [self = shared_from_this(), call](ClaimDecided decided) {
        --self->_out;
        self->on_decided(call, decided);
        self->go_on();
      };
      if (call.takes)
        _keys.take(call.key, _identity, _options.deadline, _strand, std::move(answered));
      else
        _keys.give_up(call.key, _identity, _options.deadline, _strand, std::move(answered));
    }
    if (_out == 0) finish();
  }

  void on_decided(const Call& call, const ClaimDecided& decided) {
    if (!decided.decided) return _settled.why.push_back(call.key + ": " + decided.why);
    if (!call.takes) {
      if (decided.holder != _identity) std::erase(_settled.kept, call.key);
      return;
    }
    if (!decided.holder) return;
    const bool ours = *decided.holder == _identity;
    _settled.states[call.key] = ours ? ClaimState::confirmed : ClaimState::taken_by_another;
    if (!ours || call.key != name_key(_wanted->name)) return;
    _calls.insert(_calls.end(), _old_names.begin(), _old_names.end());
    _old_names.clear();
  }

  void finish() {
    boost::asio::post(_executor, [done = std::move(_done), settled = std::move(_settled)]() mutable { done(std::move(settled)); });
  }

  ClaimKeys& _keys;
  const TenantClaimingOptions _options;
  const TenantIdentity _identity;
  const std::optional<NamedTenant> _wanted;
  const std::set<std::string> _asked_for;
  const boost::asio::any_io_executor _executor;
  const boost::asio::any_io_executor _strand;
  std::function<void(ClaimsSettled)> _done;
  std::deque<Call> _calls;      // to make
  std::deque<Call> _old_names;  // to give up once the new name is confirmed, else kept
  std::size_t _out = 0;
  ClaimsSettled _settled;
};

}  // namespace

TenantClaiming::TenantClaiming(ClaimKeys& keys, TenantClaimingOptions options) : _keys(keys), _options(options) {
  if (_options.at_once == 0) throw std::invalid_argument("claims are settled at least one at a time");
}

void TenantClaiming::settle(const TenantIdentity& identity, const std::optional<NamedTenant>& wanted, const std::vector<std::string>& dropped,
                            const std::set<std::string>& asked_for, boost::asio::any_io_executor executor, std::function<void(ClaimsSettled)> done) {
  std::make_shared<Settling>(_keys, _options, identity, wanted, asked_for, std::move(executor), std::move(done))->begin(dropped);
}

}  // namespace aonbharr::names
