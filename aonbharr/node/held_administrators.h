//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The cluster's administrators as far as this node holds them. A credential its copy knows comes in. One it
// does not know is refused only when the copy is whole: a node whose domain has no entry yet, or that is
// still catching up, has not heard of everyone, so it says it cannot tell (503) and never "nobody" (401).

#include <boost/asio/any_io_executor.hpp>
#include <functional>
#include <optional>
#include <string>

#include "dannan/admin/api.h"

namespace aonbharr::node {

class HeldAdministrators final : public dannan::admin::Verifier {
 public:
  // `held` answers from this node's copy. `lacking` says why that copy may not be whole, or nothing when it
  // is; it is called on the caller's executor, waits on nothing, and is asked before `held` is, so that a
  // copy made whole between the two is not taken to have been searched whole. `held` outlives this, and this
  // every verify.
  HeldAdministrators(dannan::admin::Verifier& held, std::function<std::optional<std::string>()> lacking);

  void verify(std::string credential, boost::asio::any_io_executor executor, std::function<void(dannan::admin::Verdict)> done) override;

 private:
  dannan::admin::Verifier& _held;
  const std::function<std::optional<std::string>()> _lacking;
};

}  // namespace aonbharr::node
