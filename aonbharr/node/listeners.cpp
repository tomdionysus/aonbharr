//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/node/listeners.h"

#include <utility>

#include "dannan/config/config.h"

namespace aonbharr::node {

dannan::listen::CertificatePaths listener_certificate(const std::string& name, const dannan::supervise::ListenerSettings& settings) {
  if (!settings.tls) throw dannan::config::ConfigError(name + ".tls.certificate is required, with " + name + ".tls.key: this listener is never in plaintext");
  if (!settings.tls->client_ca.empty())
    throw dannan::config::ConfigError(name + ".tls.ca cannot be used: no client certificate is asked for, so nothing would be checked against it");
  return *settings.tls;
}

dannan::listen::ListenerConfig listener_config(const std::string& name, const dannan::supervise::ListenerSettings& settings,
                                               std::shared_ptr<dannan::listen::Certificates> certificates) {
  dannan::listen::ListenerConfig out;
  out.name = name;
  if (!settings.address.empty()) out.host = settings.address;
  out.port = settings.port;
  out.certificates = std::move(certificates);
  out.tls.minimum = dannan::listen::TlsVersion::tls13;
  out.tls.alpn = {"http/1.1"};
  out.tls.tuning.groups = listener_group;
  out.tls.tuning.signature_algorithms = listener_signature;
  return out;
}

}  // namespace aonbharr::node
