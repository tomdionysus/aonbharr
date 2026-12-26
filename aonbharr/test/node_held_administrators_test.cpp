//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The cluster design, 3.8 and 4.1: a node that does not hold the domain's entry, or has not caught up, says so
// and never that a thing does not exist. For a credential that is Dannan's `failed`, answered 503, and not
// `unresolved`, answered 401 (RFC 9110 15.5.2).

#include <gtest/gtest.h>

#include <boost/asio/io_context.hpp>
#include <boost/asio/post.hpp>
#include <optional>
#include <string>

#include "aonbharr/node/held_administrators.h"

namespace aonbharr::node {
namespace {

using dannan::admin::Verdict;
using Kind = dannan::admin::Verdict::Kind;

class OneAdministrator final : public dannan::admin::Verifier {
 public:
  void verify(std::string credential, boost::asio::any_io_executor executor, std::function<void(Verdict)> done) override {
    Verdict verdict;
    if (credential == "the-token") {
      verdict.kind = Kind::resolved;
      verdict.principal.subject = "deploy";
    } else if (credential == "unreadable") {
      verdict.kind = Kind::failed;
      verdict.why = "its own reason";
    }
    if (asked) asked();
    boost::asio::post(executor, [done = std::move(done), verdict = std::move(verdict)]() mutable { done(std::move(verdict)); });
  }

  std::function<void()> asked;
};

class NodeHeldAdministrators : public ::testing::Test {
 protected:
  Verdict ask(const std::string& credential) {
    std::optional<Verdict> said;
    administrators.verify(credential, io.get_executor(), [&](Verdict verdict) { said = std::move(verdict); });
    EXPECT_FALSE(said) << "answered inline";
    io.restart();
    io.run();
    return said.value();
  }

  boost::asio::io_context io;
  OneAdministrator held;
  std::optional<std::string> lacking;
  HeldAdministrators administrators{held, [this] { return lacking; }};
};

TEST_F(NodeHeldAdministrators, AWholeCopySaysACredentialNamesNobody) {
  EXPECT_EQ(ask("another").kind, Kind::unresolved);
  EXPECT_EQ(ask("the-token").kind, Kind::resolved);
}

TEST_F(NodeHeldAdministrators, ACopyThatIsNotWholeCannotTellAndGivesItsReasonToTheLog) {
  lacking = "no_entry: its domain has not reached this node";
  const auto verdict = ask("another");
  EXPECT_EQ(verdict.kind, Kind::failed);
  EXPECT_NE(verdict.why.find(*lacking), std::string::npos) << verdict.why;
  EXPECT_EQ(verdict.why.find("another"), std::string::npos) << "the credential is in the reason";
}

TEST_F(NodeHeldAdministrators, WhomeverItHoldsComesInAllTheSame) {
  lacking = "catching up";
  const auto verdict = ask("the-token");
  EXPECT_EQ(verdict.kind, Kind::resolved);
  EXPECT_EQ(verdict.principal.subject, "deploy");
}

TEST_F(NodeHeldAdministrators, ACopyMadeWholeAfterItWasSearchedIsNotTakenAsSearchedWhole) {
  lacking = "catching up";
  held.asked = [this] { lacking.reset(); };
  EXPECT_EQ(ask("another").kind, Kind::failed);
}

TEST_F(NodeHeldAdministrators, AFailureOfItsOwnKeepsItsReason) {
  lacking = "catching up";
  const auto verdict = ask("unreadable");
  EXPECT_EQ(verdict.kind, Kind::failed);
  EXPECT_EQ(verdict.why, "its own reason");
}

}  // namespace
}  // namespace aonbharr::node
