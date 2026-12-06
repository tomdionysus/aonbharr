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

#include <gtest/gtest.h>
#include <sys/wait.h>

#include <array>
#include <cstdio>
#include <string>
#include <utility>

#include "aonbharr/version.h"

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

TEST(Aonbharrd, AMissingConfigFileIsRefusedAsASetting) {
  const auto [code, printed] = run("--config /nonexistent/aonbharr.yaml");
  EXPECT_EQ(code, 2) << printed;
  EXPECT_NE(printed.find("/nonexistent/aonbharr.yaml"), std::string::npos) << printed;
}

TEST(Aonbharrd, AnUnknownCommandWordExitsTwo) {
  const auto [code, printed] = run("frobnicate");
  EXPECT_EQ(code, 2) << printed;
}
