//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/node/issuers.h"

#include <utility>

namespace aonbharr::node {

dannan::listen::TlsTuning issuer_tuning(dannan::listen::TlsTuning suite, dannan::status::ScopedLogger logger, dannan::crypto::Relaxation groups,
                                        dannan::crypto::Relaxation peer) {
  // A tuple of their own: within one, an issuer takes the key share it was sent and never asks for the
  // hybrid.
  if (!groups.refuse) suite.groups += "/X25519:P-256";
  // Offered even when refused: the certificate is then refused by name and logged, rather than the
  // handshake failing unexplained.
  suite.signature_algorithms += ":ecdsa_secp256r1_sha256:ecdsa_secp384r1_sha384:ed25519";
  suite.classical.logger.emplace(std::move(logger));
  suite.classical.groups = std::move(groups);
  suite.classical.peer = std::move(peer);
  return suite;
}

}  // namespace aonbharr::node
