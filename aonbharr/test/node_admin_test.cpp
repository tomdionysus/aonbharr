//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// What the daemon tells the admin kit of itself (node/admin.h), by Tir Admin's contract: its
// docs/plugins.md for the manifest and the module, docs/admin-api.md for the cluster's member states,
// readiness and the checks. The routes and their bodies are Dannan's and proved there. /ready is open
// to anyone, so nothing a check gives as its reason may be in it. The tokens are the configuration's,
// read again when asked, and a refusal never holds a hash.

#include <gtest/gtest.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "aonbharr/node/admin.h"
#include "dannan/config/environment.h"
#include "dannan/identity/durable_file.h"
#include "dannan/test/fixtures/sim/disk.h"
#include "dannan/test/fixtures/sim/world.h"
#include "dannan/test/fixtures/stepped_time.h"
#include "dannan/test/fixtures/temp_dir.h"

namespace aonbharr::node {
namespace {

namespace sim = dannan::test::sim;
using dannan::config::ConfigError;
using dannan::status::Health;

const dannan::storage::Path web = "/usr/share/aonbharr/web";

class NodeConsoleModule : public ::testing::Test {
 protected:
  void put(const std::string& path, const std::string& text) {
    const auto whole = web / path;
    disk.make_directories(whole.parent_path()).or_throw();
    dannan::identity::durable_create_file(whole, text, disk);
  }
  std::string refusal() {
    try {
      (void)read_console_module(web, disk);
    } catch (const ConfigError& error) {
      return error.what();
    }
    return {};
  }

  sim::World world{5};
  sim::Disk disk{world.random};
};

TEST_F(NodeConsoleModule, TheManifestIsReadWholeAndItsEntrysDirectoryServed) {
  put("tir-admin.json", R"({"contract":1,"version":"0.1.0","entry":"/assets/plugin-ab12.js"})");
  put("assets/plugin-ab12.js", "export default {}");
  const auto module = read_console_module(web, disk);
  EXPECT_EQ(module.prefix, "/assets/");
  EXPECT_EQ(module.root, web / "assets");
  EXPECT_EQ(module.manifest.at("version").as_string(), "0.1.0");
  EXPECT_EQ(module.manifest.at("entry").as_string(), "/assets/plugin-ab12.js");
}

TEST_F(NodeConsoleModule, ABuildThatCannotBeServedIsRefusedByItsSettingsName) {
  EXPECT_NE(refusal().find("admin.web"), std::string::npos);
  put("tir-admin.json", R"({"contract":1,"version":"0.1.0","entry":"/assets/plugin-ab12.js"})");
  // The module it names is not there.
  EXPECT_NE(refusal().find("plugin-ab12.js"), std::string::npos);
}

TEST_F(NodeConsoleModule, AManifestThatIsNotTheContractsIsRefused) {
  put("plugin.js", "");
  put("assets/plugin.js", "");
  for (const char* text : {
           "",
           "[]",
           R"({"version":"0.1.0","entry":"/assets/plugin.js"})",
           R"({"contract":2,"entry":"/assets/plugin.js"})",
           R"({"contract":"1","entry":"/assets/plugin.js"})",
           R"({"contract":1})",
           R"({"contract":1,"entry":7})",
           R"({"contract":1,"entry":""})",
           R"({"contract":1,"entry":"assets/plugin.js"})",
           R"({"contract":1,"entry":"/assets/"})",
           R"({"contract":1,"entry":"/assets/../plugin.js"})",
           // At the root it would take the API's own paths.
           R"({"contract":1,"entry":"/plugin.js"})",
       }) {
    (void)disk.remove(web / "tir-admin.json");
    put("tir-admin.json", text);
    EXPECT_NE(refusal().find("admin.web"), std::string::npos) << text;
  }
}

class NoVariables final : public dannan::config::Environment {
 public:
  std::optional<std::string> get(const std::string&) const override { return std::nullopt; }
};

std::string entry(const std::string& subject, char digit) {
  return "    - {subject: " + subject + ", sha3_256: " + std::string(64, digit) + ", scopes: [\"aonbharr:read\"]}\n";
}

TEST(NodeAdminTokens, AreReadFromTheConfigurationAgainAtEachCall) {
  const dannan::test::TempDir directory;
  dannan::storage::PosixFileSystem files;
  const auto path = directory.path() / "config.yaml";
  const auto write = [&](const std::string& text) {
    (void)files.remove(path);
    dannan::identity::durable_create_file(path, text, files);
  };
  const NoVariables environment;
  ConfiguredTokens store(environment, {"--config", path.string()});

  write("admin:\n  page_max: 10\n");
  EXPECT_TRUE(store.tokens().empty());
  write("admin:\n  tokens:\n" + entry("backup", 'a') + entry("deploy", 'b'));
  const auto two = store.tokens();
  ASSERT_EQ(two.size(), 2u);
  EXPECT_EQ(two[0].subject, "backup");
  EXPECT_EQ(two[1].subject, "deploy");
  EXPECT_EQ(two[1].scopes, std::vector<std::string>{"aonbharr:read"});

  // One that cannot be used is refused by the setting's name, and what was given is not said.
  write("admin:\n  tokens:\n    - {subject: backup, sha3_256: cafe, scopes: [\"aonbharr:read\"]}\n");
  try {
    (void)store.tokens();
    ADD_FAILURE() << "a hash of two bytes is taken";
  } catch (const ConfigError& error) {
    EXPECT_NE(std::string(error.what()).find("admin.tokens"), std::string::npos) << error.what();
    EXPECT_EQ(std::string(error.what()).find("cafe"), std::string::npos) << error.what();
  }
}

dannan::admin::DannanMember agreed(uint8_t last, const std::string& state) {
  dannan::identity::NodeId id;
  id.bytes[15] = last;
  dannan::admin::DannanMember out;
  out.id = dannan::identity::to_string(id);
  out.state = state;
  return out;
}

dannan::membership::NodeRecord record(uint8_t last, const std::string& host, const std::optional<std::string>& version) {
  dannan::membership::NodeRecord out;
  out.id.bytes[15] = last;
  out.host = host;
  out.port = 7452;
  if (version) out.adverts[version_advert] = dannan::net::Bytes(version->begin(), version->end());
  return out;
}

TEST(NodeClusterMembers, AreTheAgreedOnesInTheContractsStates) {
  // The record of a node that is not agreed (9) is no member.
  const auto members = cluster_members({agreed(1, "present"), agreed(2, "draining"), agreed(3, "silent"), agreed(4, "departed")},
                                       {record(1, "10.0.0.1", "0.1.0"), record(2, "fd00::2", std::nullopt), record(9, "10.0.0.9", "0.1.0")});
  ASSERT_EQ(members.size(), 4u);
  EXPECT_EQ(members[0].id, agreed(1, "").id);
  EXPECT_EQ(members[0].state, "up");
  EXPECT_EQ(members[0].address, "10.0.0.1:7452");
  EXPECT_EQ(members[0].version, "0.1.0");
  EXPECT_EQ(members[1].state, "leaving");
  EXPECT_EQ(members[1].address, "[fd00::2]:7452");
  EXPECT_EQ(members[1].version, "");
  EXPECT_EQ(members[2].state, "down");
  EXPECT_EQ(members[2].address, "");
  EXPECT_EQ(members[3].state, "down");
}

class NodeAdminReadiness : public ::testing::Test {
 protected:
  NodeAdminReadiness() {
    readiness.close_declarations();
    readiness.control_plane(true);
  }

  dannan::test::SteppedWall wall;
  dannan::status::Readiness readiness{&wall};
};

TEST_F(NodeAdminReadiness, NotReadyNamesTheChecksThatFailAndNeverWhy) {
  readiness.set("aonbharr.paths", Health::not_ready, "/var/lib/aonbharr cannot be read");
  readiness.set("aonbharr.tenants", Health::not_ready, "4096 bytes over");
  readiness.set("aonbharr.serve", Health::ready);
  const auto said = admin_readiness(readiness);
  EXPECT_FALSE(said.ready);
  EXPECT_NE(said.why.find("aonbharr.paths"), std::string::npos) << said.why;
  EXPECT_NE(said.why.find("aonbharr.tenants"), std::string::npos) << said.why;
  EXPECT_EQ(said.why.find("aonbharr.serve"), std::string::npos) << said.why;
  EXPECT_EQ(said.why.find("/var/lib"), std::string::npos) << said.why;
  EXPECT_EQ(said.why.find("4096"), std::string::npos) << said.why;
}

TEST_F(NodeAdminReadiness, ADegradedNodeStillTakesWork) {
  readiness.set("aonbharr.uploads", Health::degraded, "no upload is taken");
  const auto said = admin_readiness(readiness);
  EXPECT_TRUE(said.ready);
  EXPECT_TRUE(said.why.empty());
}

TEST_F(NodeAdminReadiness, ADrainingNodeDoesNot) {
  readiness.set("aonbharr.serve", Health::ready);
  ASSERT_TRUE(admin_readiness(readiness).ready);
  readiness.drain(true, "asked by an operator at /dev/pts/3");
  const auto said = admin_readiness(readiness);
  EXPECT_FALSE(said.ready);
  EXPECT_NE(said.why.find("draining"), std::string::npos) << said.why;
  EXPECT_EQ(said.why.find("/dev"), std::string::npos) << said.why;
}

TEST_F(NodeAdminReadiness, TheChecksSayWhyToWhoMayRead) {
  readiness.set("aonbharr.serve", Health::ready);
  readiness.set("aonbharr.uploads", Health::degraded, "no upload is taken: the disk is full");
  std::map<std::string, dannan::admin::Check> found;
  for (const auto& check : admin_checks(readiness)) found[check.name] = check;
  ASSERT_TRUE(found.contains("aonbharr.serve"));
  ASSERT_TRUE(found.contains("aonbharr.uploads"));
  EXPECT_TRUE(found["aonbharr.serve"].ok);
  EXPECT_FALSE(found["aonbharr.serve"].detail);
  EXPECT_FALSE(found["aonbharr.uploads"].ok);
  EXPECT_EQ(found["aonbharr.uploads"].detail, "no upload is taken: the disk is full");
}

}  // namespace
}  // namespace aonbharr::node
