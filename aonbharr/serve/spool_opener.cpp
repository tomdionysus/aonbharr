//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/spool_opener.h"

#include <boost/asio/strand.hpp>
#include <stdexcept>
#include <string>
#include <utility>

#include "dannan/contract/thread_safety.h"
#include "dannan/contract/time_wait.h"

namespace aonbharr::serve {

namespace asio = boost::asio;

// The spool is called with the lock held, so that it is not called once stop() has returned; the
// call waits on nothing.
struct SpoolOpener::Core : std::enable_shared_from_this<Core> {
  Core(Spool& emptied, asio::any_io_executor executor, const dannan::contract::TimeSource& source, dannan::status::ScopedLogger logger, Observer told,
       dannan::sched::RetryPolicy policy)
      : spool(emptied), strand(asio::make_strand(std::move(executor))), time(source), log(std::move(logger)), observer(std::move(told)), retry(policy) {}

  Spool& spool;
  const asio::strand<asio::any_io_executor> strand;
  const dannan::contract::TimeSource& time;
  const dannan::status::ScopedLogger log;
  const Observer observer;
  const dannan::sched::RetryPolicy retry;

  dannan::contract::Mutex mutex;
  bool started DANNAN_GUARDED_BY(mutex) = false;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;
  std::shared_ptr<dannan::contract::TimeWait> wait DANNAN_GUARDED_BY(mutex);

  dannan::sched::RetryState failures;  // on the strand

  void attempt() {
    dannan::contract::Lock lock(mutex);
    if (stopped) return;
    spool.empty(strand, [weak = weak_from_this()](Spool::Emptied got) {
      if (const auto core = weak.lock()) core->ended(got);
    });
  }

  void ended(const Spool::Emptied& got) {
    {
      dannan::contract::Lock lock(mutex);
      if (stopped) return;
    }
    if (got.end == SpoolEnd::done) {
      if (failures.consecutive_failures() > 0) log.info("the spool takes uploads after " + std::to_string(failures.consecutive_failures()) + " failures");
      observer(got);
      return;
    }
    if (failures.consecutive_failures() == 0) log.warn("the spool was not emptied, so no upload is taken: " + got.why + "; retrying");
    observer(got);
    const auto now = time.now();
    const auto delay = failures.failed(retry, now).value_or(retry.max_backoff);
    auto armed = dannan::contract::TimeWait::start(strand, time, now + delay, [weak = weak_from_this()] {
      if (const auto core = weak.lock()) core->attempt();
    });
    dannan::contract::Lock lock(mutex);
    if (stopped)
      armed->cancel();
    else
      wait = std::move(armed);
  }
};

SpoolOpener::SpoolOpener(Spool& spool, boost::asio::any_io_executor executor, const dannan::contract::TimeSource& time, dannan::status::ScopedLogger log,
                         Observer observer, dannan::sched::RetryPolicy retry)
    : _core(std::make_shared<Core>(spool, std::move(executor), time, std::move(log), std::move(observer), retry)) {}

SpoolOpener::~SpoolOpener() { stop(); }

void SpoolOpener::start() {
  {
    dannan::contract::Lock lock(_core->mutex);
    if (_core->started) throw std::logic_error("spool opener: started twice");
    _core->started = true;
  }
  _core->attempt();
}

void SpoolOpener::stop() {
  std::shared_ptr<dannan::contract::TimeWait> wait;
  {
    dannan::contract::Lock lock(_core->mutex);
    _core->stopped = true;
    wait = std::move(_core->wait);
  }
  if (wait) wait->cancel();
}

}  // namespace aonbharr::serve
