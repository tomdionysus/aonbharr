//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// How aonbharrd's two listeners are set up, the HTTPS one and the operations one alike: never in
// plaintext, and by P0 TLS 1.3 with the group X25519MLKEM768 and the signature ML-DSA-65 and nothing
// else. The names are here and nowhere else, until Dannan's crypto suite can be linked and states
// them. What a browser cannot do is a named relaxation (the specification's 5.8), which is not built
// yet: there is no setting that widens this.

#include <memory>
#include <string>

#include "dannan/listen/certificates.h"
#include "dannan/listen/listener.h"
#include "dannan/supervise/node_program.h"

namespace aonbharr::node {

inline constexpr const char* listener_group = "X25519MLKEM768";
inline constexpr const char* listener_signature = "mldsa65";

// Where the listener `name`'s certificate and key are. Throws ConfigError naming the setting when
// there is none, or when a client bundle is given: no client certificate is asked for, and a bundle
// that did nothing would be taken for a check.
dannan::listen::CertificatePaths listener_certificate(const std::string& name, const dannan::supervise::ListenerSettings& settings);

// The listener `name`, serving HTTP/1.1 under `certificates`.
dannan::listen::ListenerConfig listener_config(const std::string& name, const dannan::supervise::ListenerSettings& settings,
                                               std::shared_ptr<dannan::listen::Certificates> certificates);

}  // namespace aonbharr::node
