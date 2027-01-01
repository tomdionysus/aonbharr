//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/administrators_api.h"

#include <utility>

#include "dannan/contract/thread_safety.h"

namespace aonbharr::serve {

struct AdministratorsApi::Core {
  Core(node::AdministratorsSpace& held, Lacking lack, DrawIssuer drawing, AdministratorsApiOptions given, dannan::status::ScopedLogger logger)
      : space(held), lacking(std::move(lack)), draw(std::move(drawing)), options(given), log(std::move(logger)) {}

  node::AdministratorsSpace& space;
  const Lacking lacking;
  const DrawIssuer draw;
  const AdministratorsApiOptions options;
  const dannan::status::ScopedLogger log;

  dannan::contract::Mutex mutex;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;
};

AdministratorsApi::AdministratorsApi(node::AdministratorsSpace& space, Lacking lacking, DrawIssuer draw, AdministratorsApiOptions options,
                                     dannan::status::ScopedLogger log)
    : _core(std::make_shared<Core>(space, std::move(lacking), std::move(draw), options, std::move(log))) {}

AdministratorsApi::~AdministratorsApi() { stop(); }

void AdministratorsApi::add_routes(dannan::admin::Api&) {}

void AdministratorsApi::stop() {
  dannan::contract::Lock lock(_core->mutex);
  _core->stopped = true;
}

}  // namespace aonbharr::serve
