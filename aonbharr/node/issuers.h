//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// How aonbharrd calls the Lugh issuers whose tokens its admin API takes (admin.issuers), to read their
// keys. By P0 the hybrid group and ML-DSA-65 are asked for first. An issuer is served to browsers too,
// so its certificate is a WebPKI one: what it cannot do is two named relaxations, each WARNed on every
// use and refused by a setting: issuer.groups, a classical key exchange, and issuer.peer, a classical
// certificate. An RSA certificate is under neither, and is refused.

#include "dannan/crypto/relaxation.h"
#include "dannan/listen/certificates.h"
#include "dannan/status/log.h"

namespace aonbharr::node {

inline constexpr const char* issuer_groups = "issuer.groups";
inline constexpr const char* issuer_groups_allows = "an X25519 or P-256 key exchange with an issuer of admin tokens";
inline constexpr const char* issuer_peer = "issuer.peer";
inline constexpr const char* issuer_peer_allows = "a classical certificate from an issuer of admin tokens";

// What the calls offer: the lists of `suite`, from the root, and past them what the two relaxations
// let through, their uses logged to `logger`.
dannan::listen::TlsTuning issuer_tuning(dannan::listen::TlsTuning suite, dannan::status::ScopedLogger logger, dannan::crypto::Relaxation groups,
                                        dannan::crypto::Relaxation peer);

}  // namespace aonbharr::node
