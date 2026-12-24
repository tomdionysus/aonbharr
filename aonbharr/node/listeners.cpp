//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/node/listeners.h"

#include <boost/asio/ip/address.hpp>
#include <utility>

#include "dannan/config/config.h"

namespace aonbharr::node {

bool is_loopback_address(const std::string& address) {
  boost::system::error_code error;
  const auto parsed = boost::asio::ip::make_address(address, error);
  return !error && parsed.is_loopback();
}

std::optional<dannan::listen::CertificatePaths> listener_certificate(const std::string& name, const dannan::supervise::ListenerSettings& settings,
                                                                     const dannan::crypto::Relaxation& plain) {
  if (!settings.tls) {
    if (!is_loopback_address(settings.address))
      throw dannan::config::ConfigError(name + ".tls.certificate is required, with " + name + ".tls.key: only a listener on a loopback address (" + name +
                                        ".listen.address) serves plain HTTP");
    if (plain.refuse)
      throw dannan::config::ConfigError(name + ".tls.certificate is required, with " + name + ".tls.key: the relaxation " + plain.name +
                                        " that lets a loopback listener serve plain HTTP is refused");
    return std::nullopt;
  }
  if (!settings.tls->client_ca.empty())
    throw dannan::config::ConfigError(name + ".tls.ca cannot be used: no client certificate is asked for, so nothing would be checked against it");
  if (!settings.tls->classical_chain.empty())
    throw dannan::config::ConfigError(name + ".tls.classical_certificate cannot be used: a listener serves its ML-DSA certificate alone");
  return *settings.tls;
}

dannan::listen::ListenerConfig listener_config(const std::string& name, const dannan::supervise::ListenerSettings& settings,
                                               std::shared_ptr<dannan::listen::Certificates> certificates, dannan::listen::TlsTuning tuning) {
  dannan::listen::ListenerConfig out;
  out.name = name;
  if (!settings.address.empty()) out.host = settings.address;
  out.port = settings.port;
  out.certificates = std::move(certificates);
  out.tls.minimum = dannan::listen::TlsVersion::tls13;
  out.tls.alpn = {"http/1.1"};
  out.tls.tuning = std::move(tuning);
  return out;
}

}  // namespace aonbharr::node
