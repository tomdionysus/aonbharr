//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// How aonbharrd's two listeners are set up, the HTTPS one and the operations one alike: never in
// plaintext, and by P0 TLS 1.3 with the groups and signatures of Dannan's crypto suite
// (X25519MLKEM768 and ML-DSA-65) and nothing else: the root hands in the suite's lists as a TlsTuning,
// and no algorithm is named here. What a browser cannot do is a named relaxation (the specification's
// 5.8), which is not built yet. The one exception is plain HTTP from a listener on a loopback address,
// behind a TLS front on the same host: that is the relaxation loopback.plain, which a setting refuses
// and the root WARNs on at each start. Any other address stays TLS only.

#include <memory>
#include <optional>
#include <string>

#include "dannan/crypto/relaxation.h"
#include "dannan/listen/certificates.h"
#include "dannan/listen/listener.h"
#include "dannan/supervise/node_program.h"

namespace aonbharr::node {

inline constexpr const char* plain_loopback = "loopback.plain";
inline constexpr const char* plain_loopback_allows = "plain HTTP from a listener on a loopback address, behind a TLS front on the same host";

// Whether `address` is a loopback address, as written: a name is not, as what it resolves to is not
// known here, and neither is an IPv4-mapped IPv6 address.
bool is_loopback_address(const std::string& address);

// Where the listener `name`'s certificate and key are; none: it serves plain HTTP, which a listener
// with no certificate on a loopback address does under `plain`. Throws ConfigError naming the
// setting when there is no certificate and the address is not loopback, or `plain` is refused; and
// when a client bundle is given: no client certificate is asked for, and a bundle that did nothing
// would be taken for a check; and when a classical pair is, as the relaxation it needs is not built.
std::optional<dannan::listen::CertificatePaths> listener_certificate(const std::string& name, const dannan::supervise::ListenerSettings& settings,
                                                                     const dannan::crypto::Relaxation& plain);

// The listener `name`, serving HTTP/1.1 under `certificates`, offering what `tuning` holds: the
// suite's lists, from the root. No certificates: plain HTTP (listener_certificate says when).
dannan::listen::ListenerConfig listener_config(const std::string& name, const dannan::supervise::ListenerSettings& settings,
                                               std::shared_ptr<dannan::listen::Certificates> certificates, dannan::listen::TlsTuning tuning);

}  // namespace aonbharr::node
