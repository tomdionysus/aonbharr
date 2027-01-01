//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/node/held_administrators.h"

#include <utility>

namespace aonbharr::node {

using dannan::admin::Verdict;

HeldAdministrators::HeldAdministrators(dannan::admin::Verifier& held, std::function<std::optional<std::string>()> lacking)
    : _held(held), _lacking(std::move(lacking)) {}

void HeldAdministrators::verify(std::string credential, boost::asio::any_io_executor executor, std::function<void(Verdict)> done) {
  auto why = _lacking();
  _held.verify(std::move(credential), std::move(executor), [why = std::move(why), done = std::move(done)](Verdict verdict) {
    if (verdict.kind == Verdict::Kind::unresolved && why) {
      verdict.kind = Verdict::Kind::failed;
      verdict.why = "this node may not hold every administrator: " + *why;
    }
    done(std::move(verdict));
  });
}

}  // namespace aonbharr::node
