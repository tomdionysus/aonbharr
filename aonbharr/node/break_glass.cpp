//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/node/break_glass.h"

#include <utility>

namespace aonbharr::node {

BreakGlass::BreakGlass(dannan::admin::Verifier& configured, std::function<bool()> cluster_has_its_own, std::function<void(const std::string&)> used,
                       dannan::status::ScopedLogger log)
    : _configured(configured), _cluster_has_its_own(std::move(cluster_has_its_own)), _used(std::move(used)), _log(std::move(log)) {}

void BreakGlass::verify(std::string credential, boost::asio::any_io_executor executor, std::function<void(dannan::admin::Verdict)> done) {
  _configured.verify(std::move(credential), std::move(executor), [this, done = std::move(done)](dannan::admin::Verdict verdict) {
    if (verdict.kind == dannan::admin::Verdict::Kind::resolved && _cluster_has_its_own()) {
      const auto& subject = verdict.principal.subject;
      _log.warn("break-glass: \"" + subject + "\" came in by this node's own admin.tokens, not by the cluster's administrators");
      _used(subject);
    }
    done(std::move(verdict));
  });
}

}  // namespace aonbharr::node
