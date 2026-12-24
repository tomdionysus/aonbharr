//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/node/admin.h"

#include <algorithm>
#include <span>
#include <stdexcept>
#include <utility>

#include "aonbharr/node/settings.h"

namespace aonbharr::node {

namespace admin = dannan::admin;
namespace config = dannan::config;
namespace status = dannan::status;

namespace {

config::ConfigError bad_web(const std::string& why) { return config::ConfigError("admin.web cannot be used: " + why); }

std::string address_of(const dannan::membership::NodeRecord& record) {
  if (record.host.empty()) return {};
  const bool v6 = record.host.find(':') != std::string::npos;
  return (v6 ? "[" + record.host + "]" : record.host) + ":" + std::to_string(record.port);
}

std::string state_of(const std::string& agreed) {
  if (agreed == "present") return "up";
  if (agreed == "draining") return "leaving";
  return "down";
}

}  // namespace

ConsoleModule read_console_module(const dannan::storage::Path& directory, dannan::storage::FileSystem& files) {
  const auto path = directory / console_manifest_file;
  const auto read = dannan::storage::read_whole(files, path);
  if (!read.ok()) throw bad_web("the console's manifest: " + dannan::storage::describe(read.error()));
  const auto parsed = dannan::json::parse(std::span<const uint8_t>(read.value()));
  if (!parsed || !parsed->is_object()) throw bad_web(path.string() + " is not a JSON object");

  ConsoleModule out;
  out.manifest = parsed->as_object();
  const auto* contract = out.manifest.if_contains("contract");
  if (contract == nullptr || !contract->is_int64() || contract->as_int64() != console_contract)
    throw bad_web(path.string() + " is not of contract " + std::to_string(console_contract));
  const auto* entry = out.manifest.if_contains("entry");
  if (entry == nullptr || !entry->is_string()) throw bad_web(path.string() + " names no entry");
  const std::string module(entry->as_string());
  // A directory of its own: at the root it would take every other route's path.
  const auto slash = module.rfind('/');
  if (module.empty() || module.front() != '/' || slash == 0 || slash + 1 == module.size() || module.find("..") != std::string::npos)
    throw bad_web(path.string() + " names an entry that is not a file under a directory of its own");
  const auto found = files.stat(directory / module.substr(1));
  if (!found.ok()) throw bad_web("the module its manifest names: " + dannan::storage::describe(found.error()));
  out.prefix = module.substr(0, slash + 1);
  out.root = directory / module.substr(1, slash - 1);
  return out;
}

std::vector<admin::Token> admin_tokens(const config::Settings& settings) {
  try {
    return admin::tokens_from(settings.node("admin.tokens"));
  } catch (const std::invalid_argument& bad) {
    // The kit's message names the setting and the entry.
    throw config::ConfigError(bad.what());
  }
}

ConfiguredTokens::ConfiguredTokens(const config::Environment& environment, std::vector<std::string> arguments)
    : _environment(environment), _arguments(std::move(arguments)) {}

std::vector<admin::Token> ConfiguredTokens::tokens() { return admin_tokens(program_reader(_environment).read(_arguments)); }

std::vector<admin::ClusterMember> cluster_members(const std::vector<admin::DannanMember>& agreed, const std::vector<dannan::membership::NodeRecord>& records) {
  std::vector<admin::ClusterMember> out;
  out.reserve(agreed.size());
  for (const auto& one : agreed) {
    admin::ClusterMember member;
    member.id = one.id;
    member.state = state_of(one.state);
    const auto record = std::find_if(records.begin(), records.end(), [&one](const auto& held) { return dannan::identity::to_string(held.id) == one.id; });
    if (record != records.end()) {
      member.address = address_of(*record);
      if (const auto version = record->advert(version_advert)) member.version.assign(version->begin(), version->end());
    }
    out.push_back(std::move(member));
  }
  return out;
}

admin::Readiness admin_readiness(const status::Readiness& readiness) {
  const auto health = readiness.health();
  if (readiness.draining()) return {false, "the node is draining"};
  if (health != status::Health::not_ready) return {true, {}};
  std::string failing;
  for (const auto& check : readiness.checks())
    if (check.health == status::Health::not_ready) failing += (failing.empty() ? "" : ", ") + check.name;
  return {false, failing.empty() ? "the node is starting, or could not start" : "not ready: " + failing};
}

std::vector<admin::Check> admin_checks(const status::Readiness& readiness) {
  std::vector<admin::Check> out;
  for (const auto& check : readiness.checks()) {
    admin::Check one;
    one.name = check.name;
    one.ok = check.health == status::Health::ready;
    if (!check.reason.empty()) one.detail = check.reason;
    out.push_back(std::move(one));
  }
  return out;
}

}  // namespace aonbharr::node
