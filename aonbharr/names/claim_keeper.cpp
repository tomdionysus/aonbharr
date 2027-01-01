//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/claim_keeper.h"

#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "dannan/contract/thread_safety.h"
#include "dannan/contract/time_wait.h"

namespace aonbharr::names {

namespace asio = boost::asio;
using std::chrono::milliseconds;

struct ClaimKeeper::Core : std::enable_shared_from_this<Core> {
  Core(TenantClaiming& claims, asio::any_io_executor executor, const dannan::contract::TimeSource& source, std::function<double()> drawn,
       dannan::status::ScopedLogger logger, ClaimKeeperOptions given)
      : claiming(claims), strand(asio::make_strand(std::move(executor))), time(source), draw(std::move(drawn)), log(std::move(logger)), options(given) {}

  using When = decltype(std::declval<const dannan::contract::TimeSource&>().now());

  TenantClaiming& claiming;
  const asio::strand<asio::any_io_executor> strand;
  const dannan::contract::TimeSource& time;
  const std::function<double()> draw;
  const dannan::status::ScopedLogger log;
  const ClaimKeeperOptions options;

  dannan::contract::Mutex mutex;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;
  std::shared_ptr<dannan::contract::TimeWait> wait DANNAN_GUARDED_BY(mutex);

  // On the strand.
  bool in_hand = false;     // a pass
  bool woken = false;       // while it was
  std::optional<When> due;  // the next pass; `wait` is for it
  dannan::sched::RetryState retry;

  bool is_stopped() {
    dannan::contract::Lock lock(mutex);
    return stopped;
  }

  // Up to half of it early, so that nodes woken or failed together do not go together.
  milliseconds spread(milliseconds whole) const { return whole - milliseconds(static_cast<int64_t>(static_cast<double>(whole.count()) * draw() / 2)); }

  // The sooner of this and what is waited for already stands.
  void pass_in(milliseconds delay) {
    const auto at = time.now() + delay;
    if (due && *due <= at) return;
    due = at;
    auto armed = dannan::contract::TimeWait::start(strand, time, at, [weak = weak_from_this(), at] {
      const auto core = weak.lock();
      if (core && core->due == at) core->pass();  // else one that was brought forward
    });
    std::shared_ptr<dannan::contract::TimeWait> before;
    {
      dannan::contract::Lock lock(mutex);
      before = stopped ? std::move(armed) : std::exchange(wait, std::move(armed));
    }
    if (before) before->cancel();
  }

  void wake() {
    if (is_stopped()) return;
    if (in_hand)
      woken = true;
    else
      pass_in(spread(options.spread));
  }

  void pass() {
    if (is_stopped()) return;
    due.reset();
    in_hand = true;
    claiming.settle_all(strand, [weak = weak_from_this()](ClaimsSettled settled) {
      if (const auto core = weak.lock()) core->ended(settled);
    });
  }

  void ended(const ClaimsSettled& settled) {
    if (is_stopped()) return;
    in_hand = false;
    if (settled.again) {
      const auto why =
          (settled.why.empty() ? "" : ": " + settled.why.front()) + (settled.why.size() > 1 ? ", and " + std::to_string(settled.why.size() - 1) + " more" : "");
      if (retry.consecutive_failures() == 0)
        log.warn("the claims on names and hosts are not all settled" + why + "; retrying");
      else
        log.debug("the claims on names and hosts are still not all settled" + why);
      pass_in(spread(retry.failed(options.retry, time.now()).value_or(options.retry.max_backoff)));
    } else {
      if (retry.consecutive_failures() > 0)
        log.info("the claims on names and hosts are settled after " + std::to_string(retry.consecutive_failures()) + " failures");
      retry.succeeded();
    }
    if (std::exchange(woken, false)) pass_in(spread(options.spread));
  }
};

ClaimKeeper::ClaimKeeper(TenantClaiming& claiming, asio::any_io_executor executor, const dannan::contract::TimeSource& time, std::function<double()> draw,
                         dannan::status::ScopedLogger log, ClaimKeeperOptions options)
    : _core(std::make_shared<Core>(claiming, std::move(executor), time, std::move(draw), std::move(log), options)) {}

ClaimKeeper::~ClaimKeeper() { stop(); }

void ClaimKeeper::wake() {
  asio::post(_core->strand, [weak = std::weak_ptr<Core>(_core)] {
    if (const auto core = weak.lock()) core->wake();
  });
}

void ClaimKeeper::stop() {
  std::shared_ptr<dannan::contract::TimeWait> wait;
  {
    dannan::contract::Lock lock(_core->mutex);
    _core->stopped = true;
    wait = std::move(_core->wait);
  }
  if (wait) wait->cancel();
}

}  // namespace aonbharr::names
