//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The daemon, run as a process. The version rule (CLAUDE.md, "Branches and tags"): `aonbharrd
// --version` prints the project's number, as Dannan's node-program helper words it ("<name>
// <version> (dannan x.y.z)"), and exits 0. Its settings are the helper's and Aonbharr's
// (node/settings.h), listed by --help; a setting that cannot be used, or one a node needs and was
// not given, stops it with exit 2 and one line naming it; a command word it does not know exits 2.
// `aonbharrd add-tenant` (the namespace note, "The first tenants") leaves a tenant's record in the
// node's state and prints its upload key once, only as the user the state belongs to; `aonbharrd
// set-tenant` ("A single-page app", "Changing a tenant") leaves a change there, and says so and no
// more.

#include <gtest/gtest.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_change.h"
#include "aonbharr/serve/upload_key.h"
#include "aonbharr/test/fixtures/tls_material.h"
#include "aonbharr/version.h"
#include "dannan/test/fixtures/temp_dir.h"

namespace {

// Runs the daemon with `arguments` and no AONBHARR_* variable (the build nodes have no
// /etc/aonbharr): its exit code and what it printed, both streams.
std::pair<int, std::string> run(const std::string& arguments) {
  const std::string command = "env -i " AONBHARRD_BINARY " " + arguments + " 2>&1";
  FILE* pipe = popen(command.c_str(), "r");
  if (pipe == nullptr) return {-1, "popen failed"};
  std::string printed;
  std::array<char, 256> buffer{};
  while (fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) != nullptr) printed += buffer.data();
  const int status = pclose(pipe);
  return {WIFEXITED(status) ? WEXITSTATUS(status) : -1, printed};
}

}  // namespace

TEST(Aonbharrd, VersionFlagPrintsTheProjectVersion) {
  const auto [code, printed] = run("--version");
  EXPECT_EQ(code, 0) << printed;
  const std::string expected = "aonbharrd " + std::string(aonbharr::version) + " (dannan ";
  EXPECT_EQ(printed.substr(0, expected.size()), expected) << printed;
}

TEST(Aonbharrd, HelpListsAonbharrsSettings) {
  const auto [code, printed] = run("--help");
  EXPECT_EQ(code, 0) << printed;
  for (const char* flag :
       {"--storage-data-path", "--storage-data-limit", "--storage-data-reserve-free", "--https-listen-port", "--https-tls-certificate", "--cluster-state"})
    EXPECT_NE(printed.find(flag), std::string::npos) << flag;
  EXPECT_NE(printed.find("AONBHARR_STORAGE_DATA_PATH"), std::string::npos) << printed;
}

TEST(Aonbharrd, ANodeWithoutItsStateIsRefusedAsASetting) {
  const auto [code, printed] = run("--storage-data-path /nonexistent --storage-data-limit 1000");
  EXPECT_EQ(code, 2) << printed;
  EXPECT_EQ(printed.rfind("aonbharrd: ", 0), 0u) << printed;
}

// A spool bound under one whole upload would refuse it for ever, so the node does not start with one.
// Were it to start, node.seconds ends it.
TEST(Aonbharrd, ASpoolThatCannotHoldAnUploadIsRefusedAsASetting) {
  const dannan::test::TempDir state;
  const auto key = state.path() / "cluster.key";
  std::ofstream(key) << "a test's cluster";
  const auto [code, printed] = run("--node-seconds 1 --cluster-custody-passphrase-env UNSET --cluster-listen-address 127.0.0.1 --cluster-state " +
                                   state.path().string() + " --cluster-key " + key.string() + " --storage-data-path " + (state.path() / "data").string() +
                                   " --storage-data-limit 1000000000 --spool-limit 4096");
  EXPECT_EQ(code, 2) << printed;
  EXPECT_NE(printed.find("spool.limit"), std::string::npos) << printed;
}

// Both listeners speak TLS and nothing else off loopback, so a node without a certificate for each does not
// start. The operations listener is on loopback by default, where it serves plain HTTP, so it is moved off.
TEST(Aonbharrd, AListenerWithoutItsCertificateIsRefusedAsASetting) {
  const dannan::test::TempDir state;
  const auto key = state.path() / "cluster.key";
  std::ofstream(key) << "a test's cluster";
  const auto node = "--node-seconds 1 --cluster-custody-passphrase-env UNSET --cluster-listen-address 127.0.0.1 --cluster-state " + state.path().string() +
                    " --cluster-key " + key.string() + " --storage-data-path " + (state.path() / "data").string() + " --storage-data-limit 1000000000";
  const auto [code, printed] = run(node);
  EXPECT_EQ(code, 2) << printed;
  EXPECT_NE(printed.find("https.tls.certificate"), std::string::npos) << printed;

  const auto paths = aonbharr::test::write_self_signed(state.path(), "server", aonbharr::test::ml_dsa_key());
  const auto [second, said] =
      run(node + " --https-tls-certificate " + paths.chain.string() + " --https-tls-key " + paths.key.string() + " --operations-listen-address 0.0.0.0");
  EXPECT_EQ(second, 2) << said;
  EXPECT_NE(said.find("operations.tls.certificate"), std::string::npos) << said;
}

TEST(Aonbharrd, AMissingConfigFileIsRefusedAsASetting) {
  const auto [code, printed] = run("--config /nonexistent/aonbharr.yaml");
  EXPECT_EQ(code, 2) << printed;
  EXPECT_NE(printed.find("/nonexistent/aonbharr.yaml"), std::string::npos) << printed;
}

TEST(Aonbharrd, AnUnknownCommandWordExitsTwo) {
  const auto [code, printed] = run("frobnicate");
  EXPECT_EQ(code, 2) << printed;
}

namespace {

const std::string acme = " --tenant-id acme --tenant-hosts acme.org --tenant-entries-max 1000 --tenant-upload-max 1048576";

// The line of `printed` that is a token of the key `first`, empty for none.
std::string token_in(const std::string& printed) {
  const auto at = printed.find("first.");
  return at == std::string::npos ? std::string() : printed.substr(at, printed.find('\n', at) - at);
}

}  // namespace

TEST(Aonbharrd, AddTenantLeavesItsRecordAndPrintsItsKeyOnce) {
  const dannan::test::TempDir state;
  const auto asked = "add-tenant --cluster-state " + state.path().string() + acme;
  const auto [code, printed] = run(asked);
  ASSERT_EQ(code, 0) << printed;
  const auto token = token_in(printed);
  ASSERT_EQ(token.size(), 6u + 43u) << printed;

  const auto left = state.path() / "tenants.d" / "acme";
  std::ifstream file(left, std::ios::binary);
  const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  const auto tenant = aonbharr::names::decode_tenant(bytes);
  EXPECT_EQ(aonbharr::serve::check_upload_key({"Bearer " + token}, "acme", tenant, "/a").end, aonbharr::serve::KeyEnd::granted);
  using std::filesystem::perms;
  EXPECT_EQ(std::filesystem::status(left).permissions(), perms::owner_read | perms::owner_write);
  EXPECT_EQ(std::filesystem::status(left.parent_path()).permissions(), perms::owner_all);

  // Waiting already: refused, and no key shown.
  const auto [again, said] = run(asked);
  EXPECT_EQ(again, 1) << said;
  EXPECT_EQ(token_in(said), "") << said;
}

TEST(Aonbharrd, AddTenantRefusesAStateThatIsNotItsUsers) {
  const dannan::test::TempDir own;
  // Root can give a directory away; anyone else is not the owner of the root directory.
  const bool root = ::geteuid() == 0;
  if (root) {
    ASSERT_EQ(::chown(own.path().c_str(), 1, 1), 0);
  }
  const std::string state = root ? own.path().string() : "/";
  const auto [code, printed] = run("add-tenant --cluster-state " + state + acme);
  EXPECT_EQ(code, 1) << printed;
  EXPECT_NE(printed.find(state), std::string::npos) << printed;
  EXPECT_EQ(token_in(printed), "") << printed;
  EXPECT_FALSE(std::filesystem::exists(std::filesystem::path(state) / "tenants.d"));
}

TEST(Aonbharrd, AddTenantNamesASettingItCannotUse) {
  const auto [stateless, without] = run("add-tenant" + acme);
  EXPECT_EQ(stateless, 2) << without;
  EXPECT_NE(without.find("cluster.state"), std::string::npos) << without;
  const dannan::test::TempDir state;
  const auto [code, printed] = run("add-tenant --cluster-state " + state.path().string() + " --tenant-id acme");
  EXPECT_EQ(code, 2) << printed;
  EXPECT_NE(printed.find("tenant."), std::string::npos) << printed;
}

TEST(Aonbharrd, SetTenantLeavesAChangeAndSaysItIsLeft) {
  const dannan::test::TempDir state;
  const std::string at = "set-tenant --cluster-state " + state.path().string() + " --tenant-id acme";
  const auto before = std::chrono::system_clock::now();
  const auto [code, printed] = run(at + " --tenant-fallback /index.html --tenant-referrer-policy= --tenant-headers=X-Robots-Tag:noindex");
  ASSERT_EQ(code, 0) << printed;
  EXPECT_NE(printed.find("left for the daemon"), std::string::npos) << printed;
  EXPECT_NE(printed.find("reload"), std::string::npos) << printed;

  const auto left = state.path() / "tenants.d" / "acme.change";
  std::ifstream file(left, std::ios::binary);
  const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  const auto change = aonbharr::names::decode_tenant_change(bytes);
  EXPECT_EQ(change.fallback, "/index.html");
  EXPECT_FALSE(change.cache);
  EXPECT_EQ(change.headers, (std::vector<aonbharr::names::TenantHeader>{{"referrer-policy", ""}, {"x-robots-tag", "noindex"}}));
  EXPECT_GE(change.left, std::chrono::duration_cast<std::chrono::seconds>(before.time_since_epoch()).count());

  // One waits for a tenant: a second is refused, naming the file.
  const auto [again, said] = run(at + " --tenant-fallback /other.html");
  EXPECT_EQ(again, 1) << said;
  EXPECT_NE(said.find(left.string()), std::string::npos) << said;
}

TEST(Aonbharrd, SetTenantRefusesWhatAddTenantDoes) {
  const auto [stateless, without] = run("set-tenant --tenant-id acme --tenant-fallback /index.html");
  EXPECT_EQ(stateless, 2) << without;
  EXPECT_NE(without.find("cluster.state"), std::string::npos) << without;
  const dannan::test::TempDir state;
  const auto [nothing, said] = run("set-tenant --cluster-state " + state.path().string() + " --tenant-id acme");
  EXPECT_EQ(nothing, 2) << said;
  EXPECT_FALSE(std::filesystem::exists(state.path() / "tenants.d"));

  const dannan::test::TempDir own;
  const bool root = ::geteuid() == 0;
  if (root) {
    ASSERT_EQ(::chown(own.path().c_str(), 1, 1), 0);
  }
  const std::string other = root ? own.path().string() : "/";
  const auto [code, printed] = run("set-tenant --cluster-state " + other + " --tenant-id acme --tenant-fallback /index.html");
  EXPECT_EQ(code, 1) << printed;
  EXPECT_FALSE(std::filesystem::exists(std::filesystem::path(other) / "tenants.d"));
}
