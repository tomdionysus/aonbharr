//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What aonbharrd tells Dannan's admin kit of itself, for the routes every service answers alike
// (/health, /ready, the console's manifest and module, whoami, cluster and node): the module's
// directory, the bearer tokens as configured, the cluster's members, and the node's readiness. The
// composition root makes the kit and hands it these; the routes and their bodies are the kit's, by
// Tir Admin's contract (its docs/admin-api.md and docs/plugins.md).
//
// /ready is open to anyone, so it names the checks that fail and never their reasons, which may hold
// a path or a figure; /api/v1/node gives the reasons, to a caller who may read.

#include <string>
#include <vector>

#include "dannan/admin/common.h"
#include "dannan/admin/dannan_routes.h"
#include "dannan/admin/tokens.h"
#include "dannan/config/config.h"
#include "dannan/json/json.h"
#include "dannan/membership/node_record.h"
#include "dannan/status/readiness.h"
#include "dannan/storage/file_system.h"

namespace aonbharr::node {

// The advert each member carries its aonbharrd version in, as text: Dannan's record holds none.
inline constexpr const char* version_advert = "aonbharr.version";
inline constexpr const char* console_manifest_file = "tir-admin.json";
inline constexpr int console_contract = 1;

// The console's plugin as built (dashboard/, `npm run build`): its manifest, and the directory its
// one module is in, whose every file is named by its content.
struct ConsoleModule {
  dannan::json::object manifest;
  dannan::storage::Path root;
  std::string prefix;  // where root is served, "/assets/"
};

// Reads the build in `directory`, the setting admin.web. Throws ConfigError naming that setting when
// there is no manifest, it is not of contract 1, or the module it names is not there. Waits on the disk.
ConsoleModule read_console_module(const dannan::storage::Path& directory, dannan::storage::FileSystem& files);

// The tokens of admin.tokens. Throws ConfigError naming the setting, and the entry, for one that cannot
// be used; the message never holds a hash.
std::vector<dannan::admin::Token> admin_tokens(const dannan::config::Settings& settings);

// The configured tokens, read from the configuration again at each call, by the layers the start read:
// so a reload takes up what the file now says. `environment` outlives this. Waits on the disk.
class ConfiguredTokens final : public dannan::admin::TokenStore {
 public:
  // `arguments` are the program's, without its name.
  ConfiguredTokens(const dannan::config::Environment& environment, std::vector<std::string> arguments);
  std::vector<dannan::admin::Token> tokens() override;

 private:
  const dannan::config::Environment& _environment;
  const std::vector<std::string> _arguments;
};

// The cluster as the contract has it, from the agreed roster and the records this node holds: present
// is up, draining leaving, silent and departed down. A member whose record is not held has no address,
// and one that does not say its version has none.
std::vector<dannan::admin::ClusterMember> cluster_members(const std::vector<dannan::admin::DannanMember>& agreed,
                                                          const std::vector<dannan::membership::NodeRecord>& records);

// Whether the node takes work: not while it drains, nor while it is not ready. Degraded, it does.
dannan::admin::Readiness admin_readiness(const dannan::status::Readiness& readiness);

// Every check of the node's readiness; one passes only when ready, and says why when it does not.
std::vector<dannan::admin::Check> admin_checks(const dannan::status::Readiness& readiness);

}  // namespace aonbharr::node
