//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The two listeners' set-up against P0 (CLAUDE.md) and the specification's 5.8: TLS 1.3,
// X25519MLKEM768 and ML-DSA-65 and nothing else, shown by handshakes held in memory with OpenSSL at
// both ends, and not by the names alone; and a listener with no certificate is refused as a setting,
// unless it is on a loopback address under the relaxation loopback.plain (ACTIVE.md, Decisions:
// "Plain HTTP on loopback is a named relaxation"), which a setting refuses.

#include <gtest/gtest.h>

#include <boost/asio/io_context.hpp>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "aonbharr/node/listeners.h"
#include "aonbharr/test/fixtures/tls_material.h"
#include "dannan/config/config.h"
#include "dannan/listen/connector.h"
#include "dannan/listen/stream.h"
#include "dannan/test/fixtures/stepped_time.h"
#include "dannan/test/fixtures/temp_dir.h"
#include "dannan/test/fixtures/tls_tuning.h"

namespace aonbharr::node {
namespace {

namespace listen = dannan::listen;
using dannan::config::ConfigError;

const dannan::crypto::Relaxation admitted{plain_loopback, plain_loopback_allows, false};
const dannan::crypto::Relaxation refused{plain_loopback, plain_loopback_allows, true};

dannan::supervise::ListenerSettings given(listen::CertificatePaths paths) {
  dannan::supervise::ListenerSettings out;
  out.port = 443;
  out.tls = std::move(paths);
  return out;
}

std::string refusal(const std::string& name, const dannan::supervise::ListenerSettings& settings, const dannan::crypto::Relaxation& plain = admitted) {
  try {
    (void)listener_certificate(name, settings, plain);
  } catch (const ConfigError& error) {
    return error.what();
  }
  return {};
}

// The same on loopback and any free port: a listener binds when it starts, and a node that runs
// these cases may have its own server on 443.
dannan::supervise::ListenerSettings bindable(listen::CertificatePaths paths) {
  auto out = given(std::move(paths));
  out.address = "127.0.0.1";
  out.port = 0;
  return out;
}

// A listener as the daemon sets it up, and clients that reach it in memory.
class Handshakes {
 public:
  explicit Handshakes(const aonbharr::test::Key& key)
      : _paths(aonbharr::test::write_self_signed(_directory.path(), "server", key)),
        _listener(_io, listener_config("https", bindable(_paths), std::make_shared<listen::Certificates>(_paths), dannan::test::suite_tuning()), &_time),
        _connector(_io, {}, &_time) {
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
                     [&](std::shared_ptr<listen::Stream> stream, std::string reason) {
                       made = std::move(stream);
                       why = std::move(reason);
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
  dannan::test::SteppedTime _time;  // never stepped: no handshake here waits out its deadline
  listen::StreamListener _listener;
  listen::StreamConnector _connector;
};

TEST(NodeListeners, AListenerWithNoCertificateIsRefusedByItsSettingsName) {
  EXPECT_NE(refusal("https", {}).find("https.tls.certificate"), std::string::npos);
  EXPECT_NE(refusal("operations", {}).find("operations.tls.certificate"), std::string::npos);
  const auto paths = listener_certificate("https", given({"/a.crt", "/a.key", {}}), admitted);
  ASSERT_TRUE(paths);
  EXPECT_EQ(paths->chain, "/a.crt");
  EXPECT_EQ(paths->key, "/a.key");
}

dannan::supervise::ListenerSettings bare(const std::string& address) {
  dannan::supervise::ListenerSettings out;
  out.address = address;
  out.port = 8080;
  return out;
}

TEST(NodeListeners, AListenerOnALoopbackAddressWithNoCertificateServesPlainHttp) {
  for (const char* address : {"127.0.0.1", "127.8.9.10", "::1"}) {
    std::optional<listen::CertificatePaths> paths{listen::CertificatePaths{}};
    EXPECT_NO_THROW(paths = listener_certificate("https", bare(address), admitted)) << address;
    EXPECT_FALSE(paths) << address;
  }
  EXPECT_EQ(listener_config("https", bare("127.0.0.1"), nullptr, dannan::test::suite_tuning()).certificates, nullptr);
}

TEST(NodeListeners, PlainHttpOnAnyAddressNotLoopbackIsRefused) {
  // A name is not an address: what it resolves to is not known here.
  for (const char* address : {"", "0.0.0.0", "::", "10.0.0.1", "::ffff:127.0.0.1", "localhost", "128.0.0.1"}) {
    const auto why = refusal("https", bare(address));
    EXPECT_NE(why.find("https.tls.certificate"), std::string::npos) << address;
    EXPECT_NE(why.find("loopback"), std::string::npos) << address;
  }
}

TEST(NodeListeners, PlainHttpOnLoopbackIsRefusedWhenItsRelaxationIs) {
  const auto why = refusal("operations", bare("127.0.0.1"), refused);
  EXPECT_NE(why.find("operations.tls.certificate"), std::string::npos);
  EXPECT_NE(why.find(plain_loopback), std::string::npos);
  // A certificate needs no relaxation, refused or not.
  EXPECT_TRUE(listener_certificate("operations", given({"/a.crt", "/a.key", {}}), refused));
}

TEST(NodeListeners, AClientBundleNothingWouldReadIsRefused) {
  EXPECT_NE(refusal("operations", given({"/a.crt", "/a.key", "/clients.pem"})).find("operations.tls.ca"), std::string::npos);
}

// A pair for clients that cannot verify ML-DSA is a relaxation (P0), and is not taken before its
// relaxation is built: a setting that did nothing would be taken for one that did.
TEST(NodeListeners, AClassicalPairIsRefused) {
  listen::CertificatePaths paths{"/a.crt", "/a.key", {}};
  paths.classical_chain = "/ecdsa.crt";
  paths.classical_key = "/ecdsa.key";
  EXPECT_NE(refusal("https", given(paths)).find("https.tls.classical_certificate"), std::string::npos);
}

TEST(NodeListeners, TheAddressAndPortAreTheSettings) {
  auto settings = given({"/a.crt", "/a.key", {}});
  settings.address = "10.0.0.1";
  settings.port = 9443;
  const auto config = listener_config("operations", settings, nullptr, dannan::test::suite_tuning());
  EXPECT_EQ(config.name, "operations");
  EXPECT_EQ(config.host, "10.0.0.1");
  EXPECT_EQ(config.port, 9443);
  settings.address.clear();
  EXPECT_EQ(listener_config("https", settings, nullptr, dannan::test::suite_tuning()).host, listen::ListenerConfig{}.host);
}

TEST(NodeListeners, TheListenerOffersTheSuitesListsAndNothingOfItsOwn) {
  const auto config = listener_config("https", given({"/a.crt", "/a.key", {}}), nullptr, dannan::test::suite_tuning());
  EXPECT_EQ(config.tls.tuning.groups, dannan::test::hybrid_group);
  EXPECT_EQ(config.tls.tuning.signature_algorithms, dannan::test::mldsa_signature);
  EXPECT_EQ(config.tls.minimum, listen::TlsVersion::tls13);
  EXPECT_FALSE(config.tls.tuning.classical.groups);
  EXPECT_FALSE(config.tls.tuning.classical.certificate);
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

// A classical certificate needs its relaxation, which the listener is not given: it is refused when the
// listener is set up, so it serves no one.
TEST(NodeListeners, AnEcdsaCertificateServesNoClient) {
  std::string reason;
  try {
    Handshakes handshakes(aonbharr::test::ecdsa_key());
  } catch (const std::exception& error) {
    reason = error.what();
  }
  EXPECT_NE(reason.find("classical"), std::string::npos) << reason;
}

}  // namespace
}  // namespace aonbharr::node
