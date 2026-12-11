//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The two listeners' set-up against P0 (CLAUDE.md) and the specification's 5.8: TLS 1.3,
// X25519MLKEM768 and ML-DSA-65 and nothing else, shown by handshakes held in memory with OpenSSL at
// both ends, and not by the names alone; and a listener with no certificate is refused as a setting.

#include <gtest/gtest.h>

#include <boost/asio/io_context.hpp>
#include <chrono>
#include <memory>
#include <string>
#include <utility>

#include "aonbharr/node/listeners.h"
#include "aonbharr/test/fixtures/tls_material.h"
#include "dannan/config/config.h"
#include "dannan/listen/connector.h"
#include "dannan/listen/stream.h"
#include "dannan/test/fixtures/temp_dir.h"

namespace aonbharr::node {
namespace {

namespace listen = dannan::listen;
using dannan::config::ConfigError;

dannan::supervise::ListenerSettings given(listen::CertificatePaths paths) {
  dannan::supervise::ListenerSettings out;
  out.port = 443;
  out.tls = std::move(paths);
  return out;
}

std::string refusal(const std::string& name, const dannan::supervise::ListenerSettings& settings) {
  try {
    (void)listener_certificate(name, settings);
  } catch (const ConfigError& error) {
    return error.what();
  }
  return {};
}

// A listener as the daemon sets it up, and clients that reach it in memory.
class Handshakes {
 public:
  explicit Handshakes(const aonbharr::test::Key& key)
      : _paths(aonbharr::test::write_self_signed(_directory.path(), "server", key)),
        _listener(_io, listener_config("https", given(_paths), std::make_shared<listen::Certificates>(_paths))),
        _connector(_io, {}) {
    _listener.start(_io.get_executor(), [](std::shared_ptr<listen::Stream>) {});
  }
  ~Handshakes() {
    _listener.stop();
    _connector.close_all();
  }

  // What a client with everything P0 asks for offers.
  listen::ClientTls post_quantum() const {
    listen::ClientTls out;
    out.trust = std::make_shared<listen::ClientTrust>(_paths.chain);
    out.server_name = "localhost";
    out.minimum = listen::TlsVersion::tls13;
    out.alpn = {"http/1.1"};
    out.tuning.groups = "X25519MLKEM768";
    out.tuning.signature_algorithms = "mldsa65";
    return out;
  }
  // The stream, none when the handshake was refused.
  std::shared_ptr<listen::Stream> connect(listen::ClientTls tls) {
    std::shared_ptr<listen::Stream> made;
    bool told = false;
    _connector.adopt(_io.get_executor(), _listener.inject(_io.get_executor()).client, std::move(tls), std::chrono::seconds(10),
                     [&](std::shared_ptr<listen::Stream> stream, std::string refused) {
                       made = std::move(stream);
                       why = std::move(refused);
                       told = true;
                       _io.stop();
                     });
    _io.restart();
    _io.run_for(std::chrono::seconds(20));
    EXPECT_TRUE(told) << "the handshake never ended";
    return made;
  }

  std::string why;

 private:
  dannan::test::TempDir _directory;
  listen::CertificatePaths _paths;
  boost::asio::io_context _io;
  listen::StreamListener _listener;
  listen::StreamConnector _connector;
};

TEST(NodeListeners, AListenerWithNoCertificateIsRefusedByItsSettingsName) {
  EXPECT_NE(refusal("https", {}).find("https.tls.certificate"), std::string::npos);
  EXPECT_NE(refusal("operations", {}).find("operations.tls.certificate"), std::string::npos);
  const auto paths = listener_certificate("https", given({"/a.crt", "/a.key", {}}));
  EXPECT_EQ(paths.chain, "/a.crt");
  EXPECT_EQ(paths.key, "/a.key");
}

TEST(NodeListeners, AClientBundleNothingWouldReadIsRefused) {
  EXPECT_NE(refusal("operations", given({"/a.crt", "/a.key", "/clients.pem"})).find("operations.tls.ca"), std::string::npos);
}

TEST(NodeListeners, TheAddressAndPortAreTheSettings) {
  auto settings = given({"/a.crt", "/a.key", {}});
  settings.address = "10.0.0.1";
  settings.port = 9443;
  const auto config = listener_config("operations", settings, nullptr);
  EXPECT_EQ(config.name, "operations");
  EXPECT_EQ(config.host, "10.0.0.1");
  EXPECT_EQ(config.port, 9443);
  settings.address.clear();
  EXPECT_EQ(listener_config("https", settings, nullptr).host, listen::ListenerConfig{}.host);
}

TEST(NodeListeners, APostQuantumClientIsServed) {
  Handshakes handshakes(aonbharr::test::ml_dsa_key());
  const auto stream = handshakes.connect(handshakes.post_quantum());
  ASSERT_TRUE(stream) << handshakes.why;
  EXPECT_TRUE(stream->is_tls());
  EXPECT_EQ(stream->alpn(), "http/1.1");
}

TEST(NodeListeners, AClientWithoutThePostQuantumGroupIsRefused) {
  Handshakes handshakes(aonbharr::test::ml_dsa_key());
  for (const char* group : {"X25519", "P-256", "MLKEM768"}) {
    auto tls = handshakes.post_quantum();
    tls.tuning.groups = group;
    EXPECT_FALSE(handshakes.connect(tls)) << group;
  }
  // The refusals were the group's: the same client with it is served.
  EXPECT_TRUE(handshakes.connect(handshakes.post_quantum())) << handshakes.why;
}

TEST(NodeListeners, AClientOfTls12IsRefused) {
  Handshakes handshakes(aonbharr::test::ml_dsa_key());
  auto tls = handshakes.post_quantum();
  tls.minimum = listen::TlsVersion::tls12;
  tls.tuning = {};
  tls.tuning.maximum = listen::TlsVersion::tls12;
  EXPECT_FALSE(handshakes.connect(tls));
  EXPECT_TRUE(handshakes.connect(handshakes.post_quantum())) << handshakes.why;
}

TEST(NodeListeners, AClientThatTakesNoPostQuantumSignatureIsRefused) {
  Handshakes handshakes(aonbharr::test::ml_dsa_key());
  auto tls = handshakes.post_quantum();
  tls.tuning.signature_algorithms = "ecdsa_secp256r1_sha256:ed25519";
  EXPECT_FALSE(handshakes.connect(tls));
  EXPECT_TRUE(handshakes.connect(handshakes.post_quantum())) << handshakes.why;
}

// The relaxation aonbharr_webpki_ecdsa is not built: until it is, such a certificate serves no one.
TEST(NodeListeners, AnEcdsaCertificateServesNoClient) {
  Handshakes handshakes(aonbharr::test::ecdsa_key());
  auto tls = handshakes.post_quantum();
  tls.tuning.signature_algorithms = "mldsa65:ecdsa_secp256r1_sha256";
  EXPECT_FALSE(handshakes.connect(tls));
}

}  // namespace
}  // namespace aonbharr::node
