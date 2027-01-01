//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The cluster design, 3.8: administrators are the cluster's from founding, and a node's own setting is then
// a break-glass, each use of it logged and reported. The credential is never in what is said.

#include <gtest/gtest.h>

#include <boost/asio/io_context.hpp>
#include <boost/asio/post.hpp>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "aonbharr/node/break_glass.h"
#include "dannan/test/fixtures/recording_sink.h"

namespace aonbharr::node {
namespace {

using dannan::admin::Verdict;
using dannan::status::LogLevel;

class OneToken final : public dannan::admin::Verifier {
 public:
  void verify(std::string credential, boost::asio::any_io_executor executor, std::function<void(Verdict)> done) override {
    Verdict verdict;
    if (credential == "the-token") {
      verdict.kind = Verdict::Kind::resolved;
      verdict.principal.subject = "deploy";
      verdict.principal.scopes = {"aonbharr:admin"};
    }
    boost::asio::post(executor, [done = std::move(done), verdict = std::move(verdict)]() mutable { done(std::move(verdict)); });
  }
};

class NodeBreakGlass : public ::testing::Test {
 protected:
  Verdict ask(const std::string& credential) {
    std::optional<Verdict> said;
    glass.verify(credential, io.get_executor(), [&](Verdict verdict) { said = std::move(verdict); });
    EXPECT_FALSE(said) << "answered inline";
    io.restart();
    io.run();
    return said.value();
  }

  boost::asio::io_context io;
  OneToken configured;
  bool founded = false;
  std::vector<std::string> reported;
  std::shared_ptr<dannan::test::RecordingSink> log = std::make_shared<dannan::test::RecordingSink>();
  BreakGlass glass{configured, [this] { return founded; }, [this](const std::string& subject) { reported.push_back(subject); },
                   dannan::status::ScopedLogger(log, "aonbharr.admin")};
};

TEST_F(NodeBreakGlass, EachUseIsLoggedAndReportedOnceTheClusterHasItsOwn) {
  founded = true;
  for (size_t uses = 1; uses <= 2; ++uses) {
    const auto verdict = ask("the-token");
    EXPECT_EQ(verdict.kind, Verdict::Kind::resolved);
    EXPECT_EQ(verdict.principal.scopes, std::vector<std::string>{"aonbharr:admin"});
    EXPECT_EQ(log->count(LogLevel::warn, "deploy"), uses) << log->text();
    EXPECT_EQ(reported.size(), uses);
  }
  EXPECT_EQ(reported.back(), "deploy");
  EXPECT_EQ(log->text().find("the-token"), std::string::npos) << "the credential is in the log";
}

TEST_F(NodeBreakGlass, BeforeThatTheConfiguredOnesAreTheOnlyOnesAndNothingIsSaid) {
  EXPECT_EQ(ask("the-token").kind, Verdict::Kind::resolved);
  EXPECT_EQ(log->count(LogLevel::warn, ""), 0u) << log->text();
  EXPECT_TRUE(reported.empty());
}

TEST_F(NodeBreakGlass, ACredentialThatIsNotConfiguredIsNoUse) {
  founded = true;
  EXPECT_NE(ask("another").kind, Verdict::Kind::resolved);
  EXPECT_EQ(log->count(LogLevel::warn, ""), 0u) << log->text();
  EXPECT_TRUE(reported.empty());
}

}  // namespace
}  // namespace aonbharr::node
