//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/node/settings.h"

#include <algorithm>
#include <limits>
#include <memory>
#include <string>
#include <utility>

namespace aonbharr::node {

namespace config = dannan::config;
using Kind = config::Setting::Kind;

// Each flag and variable is made from its key by Dannan's docs/config.md rule.
void add_settings(config::Reader& reader) {
  reader.settings.push_back(
      {"storage.data.path", Kind::value, "--storage-data-path", "AONBHARR_STORAGE_DATA_PATH", "the store's DATA directory, where files' bytes live"});
  reader.settings.push_back(
      {"storage.data.limit", Kind::value, "--storage-data-limit", "AONBHARR_STORAGE_DATA_LIMIT", "the most bytes the DATA directory holds"});
  reader.settings.push_back({"storage.data.reserve_free", Kind::value, "--storage-data-reserve-free", "AONBHARR_STORAGE_DATA_RESERVE_FREE",
                             "free bytes the DATA directory's filesystem keeps"});
  dannan::supervise::add_listener_settings(reader, std::string(settings_prefix), "https", https_default_port);
  dannan::supervise::add_listener_settings(reader, std::string(settings_prefix), "operations", operations_default_port);
  reader.settings.push_back({"spool.path", Kind::value, "--spool-path", "AONBHARR_SPOOL_PATH", "the directory uploads wait in, the spool's alone"});
  reader.settings.push_back({"spool.limit", Kind::value, "--spool-limit", "AONBHARR_SPOOL_LIMIT", "the most bytes uploads hold in the spool"});
  reader.settings.push_back({"spool.principal_limit", Kind::value, "--spool-principal-limit", "AONBHARR_SPOOL_PRINCIPAL_LIMIT",
                             "the most bytes one principal's uploads hold in the spool"});
}

config::Reader program_reader(const config::Environment& environment) {
  config::Reader reader;
  dannan::supervise::add_program_settings(reader, std::string(settings_prefix));
  add_settings(reader);
  reader.config_variable = std::string(settings_prefix) + "_CONFIG";
  reader.default_path = default_config;
  reader.environment = &environment;
  return reader;
}

void require_node(const config::Settings& settings, const dannan::NodeConfig& node) {
  if (node.state_path.empty()) throw config::ConfigError("cluster.state is required: the node's state directory");
  if (!settings.find("cluster.key")) throw config::ConfigError("cluster.key is required: the store's key is derived from it");
}

NodeSettings node_settings(const config::Settings& settings) {
  NodeSettings out;
  out.https = dannan::supervise::listener_settings(settings, "https", https_default_port);
  out.operations = dannan::supervise::listener_settings(settings, "operations", operations_default_port);
  if (out.operations.address.empty()) out.operations.address = operations_default_address;
  return out;
}

dagda::NodeOptions store_options(const config::Settings& settings, const dannan::NodeConfig& node) {
  require_node(settings, node);
  dagda::NodeOptions out;
  out.state = node.state_path / "dagda";
  out.key = std::make_shared<const dagda::domain::StorageKey>(dagda::domain::StorageKey::derive_v1(node.key));
  out.heads = true;
  constexpr int64_t most = std::numeric_limits<int64_t>::max();
  const auto path = settings.path_of("storage.data.path");
  const auto limit = settings.number("storage.data.limit", 1, most);
  const auto reserve = settings.number("storage.data.reserve_free", 0, most);
  if (!path) throw config::ConfigError("storage.data.path is required: files' bytes live in the store's DATA directory");
  if (!limit) throw config::ConfigError("storage.data.limit is required with storage.data.path");
  out.pool.backends.push_back({*path, static_cast<uint64_t>(*limit), static_cast<uint64_t>(reserve.value_or(0))});
  return out;
}

serve::SpoolOptions spool_options(const config::Settings& settings, const dannan::NodeConfig& node, uint64_t extent_bytes) {
  constexpr uint64_t most = std::numeric_limits<int64_t>::max();
  // A bound under one whole upload would refuse it for ever.
  const uint64_t least = std::max(extent_bytes, serve::spool_charge_min_bytes);
  serve::SpoolOptions out;
  out.directory = settings.path_of("spool.path").value_or(node.state_path / "spool");
  out.max_bytes = settings.number("spool.limit", least, most).value_or(spool_default_bytes);
  const auto principal = settings.number("spool.principal_limit", least, most);
  if (principal && *principal > out.max_bytes) throw config::ConfigError("spool.principal_limit is more than spool.limit");
  out.principal_max_bytes = principal.value_or(std::min(spool_principal_default_bytes, out.max_bytes));
  return out;
}

}  // namespace aonbharr::node
