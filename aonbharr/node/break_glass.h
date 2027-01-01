//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The node's own administrators once the cluster has its own (the cluster design, 3.8): whoever is
// configured on this machine may still come in by it, and each time they do it is logged at WARN and told
// to `used`, which reports it to the cluster. Until then the configured ones are the only ones, and a use
// is nothing to remark on. Asked last, after the cluster's administrators and the issuers, so what
// resolves here is what nothing else would have let in.
//
// `configured` is made of what still_granted() leaves of the setting (node/administrators_seed.h), made
// again whenever this node's copy of the administrators changes: a removal stops the setting too.

#include <boost/asio/any_io_executor.hpp>
#include <functional>
#include <string>

#include "dannan/admin/api.h"
#include "dannan/status/log.h"

namespace aonbharr::node {

class BreakGlass final : public dannan::admin::Verifier {
 public:
  // `cluster_has_its_own` and `used` are called on the caller's executor and wait on nothing. `configured`
  // outlives this, and this every verify.
  BreakGlass(dannan::admin::Verifier& configured, std::function<bool()> cluster_has_its_own, std::function<void(const std::string& subject)> used,
             dannan::status::ScopedLogger log);

  void verify(std::string credential, boost::asio::any_io_executor executor, std::function<void(dannan::admin::Verdict)> done) override;

 private:
  dannan::admin::Verifier& _configured;
  const std::function<bool()> _cluster_has_its_own;
  const std::function<void(const std::string&)> _used;
  const dannan::status::ScopedLogger _log;
};

}  // namespace aonbharr::node
