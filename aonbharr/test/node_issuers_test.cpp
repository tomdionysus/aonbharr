//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// What a call to an issuer of admin tokens offers, against P0 (CLAUDE.md) and ACTIVE.md, Decisions,
// "Lugh's tokens at the admin API": the suite's own first, and past it only what the relaxations
// issuer.groups and issuer.peer let through; and no RSA under either. Then an issuer's keys read over
// a real connection: only from a server whose certificate chains to admin.issuer_ca.

#include <gtest/gtest.h>

#include <boost/asio/io_context.hpp>
#include <boost/asio/post.hpp>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "aonbharr/node/issuers.h"
#include "aonbharr/node/listeners.h"
#include "aonbharr/test/fixtures/tls_material.h"
#include "dannan/http/server.h"
#include "dannan/identity/signing.h"
#include "dannan/test/fixtures/environment.h"
#include "dannan/test/fixtures/recording_sink.h"
#include "dannan/test/fixtures/stepped_time.h"
#include "dannan/test/fixtures/temp_dir.h"
#include "dannan/test/fixtures/tls_tuning.h"
#include "lugh/client/relying_party.h"
#include "lugh/client/testing.h"

namespace aonbharr::node {
namespace {

dannan::listen::TlsTuning tuning(bool refuse_groups, bool refuse_peer) {
  return issuer_tuning(dannan::test::suite_tuning(), dannan::status::ScopedLogger(std::make_shared<dannan::test::RecordingSink>(), "aonbharr.issuers"),
                       {issuer_groups, issuer_groups_allows, refuse_groups}, {issuer_peer, issuer_peer_allows, refuse_peer});
}

TEST(NodeIssuers, TheSuitesAreAskedForFirstAndTheClassicalGroupsAreATupleOfTheirOwn) {
  const auto offered = tuning(false, false);
  EXPECT_EQ(offered.groups, std::string(dannan::test::hybrid_group) + "/X25519:P-256");
  EXPECT_EQ(offered.signature_algorithms.rfind(dannan::test::mldsa_signature, 0), 0u) << offered.signature_algorithms;
}

TEST(NodeIssuers, RefusedGroupsAreNotOffered) { EXPECT_EQ(tuning(true, false).groups, dannan::test::hybrid_group); }

// Offered even when refused: the certificate is then refused by name and logged, not lost in a
// handshake that fails unexplained.
TEST(NodeIssuers, EachRelaxationIsNamedAndCarriesItsRefusal) {
  for (const bool refuse : {false, true}) {
    const auto offered = tuning(refuse, refuse);
    EXPECT_TRUE(offered.classical.logger.has_value());
    ASSERT_TRUE(offered.classical.groups && offered.classical.peer);
    EXPECT_EQ(offered.classical.groups->name, "issuer.groups");
    EXPECT_EQ(offered.classical.groups->refuse, refuse);
    EXPECT_EQ(offered.classical.peer->name, "issuer.peer");
    EXPECT_EQ(offered.classical.peer->refuse, refuse);
    EXPECT_NE(offered.signature_algorithms.find("ecdsa_secp384r1_sha384"), std::string::npos) << offered.signature_algorithms;
  }
}

TEST(NodeIssuers, NoRsaIsOffered) {
  const auto offered = tuning(false, false).signature_algorithms;
  EXPECT_EQ(offered.find("rsa"), std::string::npos) << offered;
  EXPECT_EQ(offered.find("RSA"), std::string::npos) << offered;
}

using KeysState = lugh::client::HttpsKeySource::State;

// An issuer on a loopback port, its certificate ML-DSA-65 and its own root, answering discovery and its
// keys. Client and server run on one io context, and the clock stands still.
class Issuer {
 public:
  Issuer() : _paths(aonbharr::test::write_self_signed(_directory.path(), "issuer", aonbharr::test::ml_dsa_key())), _listener(_io, _listening(), &_time) {
    dannan::http::Router router;
    router.add(dannan::http::Verb::get, "/.well-known/openid-configuration", [this](std::shared_ptr<dannan::http::Exchange> exchange) {
      exchange->respond_json(dannan::http::Status::ok, {{"issuer", name()}, {"jwks_uri", name() + "/jwks"}});
    });
    router.add(dannan::http::Verb::get, "/jwks", [this](std::shared_ptr<dannan::http::Exchange> exchange) {
      exchange->respond_json(dannan::http::Status::ok, lugh::client::testing::jwks(_key, "k1"));
    });
    dannan::http::ServerOptions bounds;
    bounds.time = &_time;
    _server = std::make_unique<dannan::http::Server>(_io.get_executor(), bounds, std::move(router), nullptr, dannan::status::ScopedLogger(_log, "http"));
    _server->serve(_listener);
  }
  ~Issuer() {
    bool stopped = false;
    // On the io context: from outside, the listener waits for its acceptor's close, which nothing else runs.
    boost::asio::post(_io, [this, &stopped] { _server->stop([&stopped] { stopped = true; }); });
    EXPECT_TRUE(_until([&stopped] { return stopped; })) << "the issuer never stopped";
  }

  std::string name() const { return "https://localhost:" + std::to_string(_listener.port()); }
  const std::filesystem::path& root() const { return _paths.chain; }
  const std::filesystem::path& directory() const { return _directory.path(); }

  // What the first try to read the keys came to, trusting `ca`, both relaxations refused.
  lugh::client::HttpsKeySource::IssuerStatus read_keys(const std::filesystem::path& ca) {
    lugh::client::RelyingParty::Settings trusted;
    trusted.issuers = {name()};
    trusted.audience = "aonbharr";
    trusted.ca_path = ca.string();
    trusted.tls = tuning(true, true);
    lugh::client::RelyingParty party(_io, std::move(trusted), _time, _wall, _environment);
    party.start();
    const auto tried = [&party] {
      const auto status = party.status().at(0);
      return status.state != KeysState::waiting || status.failures > 0;
    };
    EXPECT_TRUE(_until(tried)) << "the keys were neither read nor refused";
    return party.status().at(0);
  }

 private:
  dannan::listen::ListenerConfig _listening() const {
    dannan::supervise::ListenerSettings settings;
    settings.address = "127.0.0.1";
    settings.port = 0;
    settings.tls = _paths;
    return listener_config("https", settings, std::make_shared<dannan::listen::Certificates>(_paths), dannan::test::suite_tuning());
  }
  bool _until(const std::function<bool()>& reached) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    _io.restart();
    while (!reached() && std::chrono::steady_clock::now() < deadline) _io.run_one_for(std::chrono::seconds(1));
    return reached();
  }

  dannan::test::TempDir _directory;
  dannan::listen::CertificatePaths _paths;
  const dannan::identity::SigningKey _key = dannan::identity::SigningKey::generate(dannan::identity::SigningAlgorithm::es256);
  dannan::test::SteppedTime _time;
  dannan::test::SteppedWall _wall;
  dannan::test::GivenEnvironment _environment;
  std::shared_ptr<dannan::test::RecordingSink> _log = std::make_shared<dannan::test::RecordingSink>();
  boost::asio::io_context _io;
  dannan::listen::StreamListener _listener;
  std::unique_ptr<dannan::http::Server> _server;
};

TEST(NodeIssuers, AnIssuersKeysAreReadOverHttpsWithTheNamedRoot) {
  Issuer issuer;
  const auto status = issuer.read_keys(issuer.root());
  EXPECT_EQ(status.state, KeysState::fresh) << status.last_error;
  EXPECT_EQ(status.keys, 1u);
}

TEST(NodeIssuers, AnIssuerWhoseCertificateHasAnotherRootGivesNoKeys) {
  Issuer issuer;
  const auto other = aonbharr::test::write_self_signed(issuer.directory(), "other", aonbharr::test::ml_dsa_key());
  const auto status = issuer.read_keys(other.chain);
  EXPECT_EQ(status.state, KeysState::waiting);
  EXPECT_EQ(status.keys, 0u);
  EXPECT_NE(status.last_error.find("the server's certificate: "), std::string::npos) << status.last_error;
}

}  // namespace
}  // namespace aonbharr::node
