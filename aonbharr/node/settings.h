//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// aonbharrd's own settings. Its main is Dannan's node-program helper, which reads cluster.*, log.*
// and node.* for every node program of the stack, in the stack's pattern (Dannan's
// docs/config.md): defaults, the YAML file (--config, $AONBHARR_CONFIG, else
// /etc/aonbharr/config.yaml if it exists), secrets.yaml beside it, AONBHARR_* variables, then
// flags. Configuration holds node-local facts only; what the cluster shares lives in Dagda.
// Aonbharr adds:
//
//   storage.data.path, storage.data.limit, storage.data.reserve_free: the node's Dagda store's
//     DATA backend, where files' bytes live. Required until the edge (a member holding no stored
//     copies) is built.
//   https.listen.address, https.listen.port (default 443), https.tls.certificate, https.tls.key,
//     https.tls.ca: the HTTPS listener, named as Dannan's helper names every listener.
//
// The Dagda store is the stack's (its state in "dagda" under the node's state directory, its key
// derived from the cluster key, heads on). Every refusal is a dannan::config::ConfigError naming
// the key, so a setting that cannot be used stops the start (exit 2).

#include <cstdint>
#include <string_view>

#include "dagda/node.h"
#include "dannan/config/config.h"
#include "dannan/node.h"
#include "dannan/supervise/node_program.h"

namespace aonbharr::node {

inline constexpr std::string_view settings_prefix = "AONBHARR";
// Read when no file is named and it exists.
inline constexpr const char* default_config = "/etc/aonbharr/config.yaml";
inline constexpr uint16_t https_default_port = 443;

struct NodeSettings {
  dannan::supervise::ListenerSettings https;
};

// Adds Aonbharr's own settings to the helper's reader.
void add_settings(dannan::config::Reader& reader);

// The reader the node-program helper reads aonbharrd's command line with: Dannan's program settings
// and Aonbharr's, under its prefix, its variables read from `environment`.
dannan::config::Reader program_reader(const dannan::config::Environment& environment);

// Aonbharr's rule for a node, after Dannan's: a state directory, and a cluster key, from which the
// store's key is derived.
void require_node(const dannan::config::Settings& settings, const dannan::NodeConfig& node);

// Aonbharr's settings, checked.
NodeSettings node_settings(const dannan::config::Settings& settings);

// The node's Dagda store, as the header says.
dagda::NodeOptions store_options(const dannan::config::Settings& settings, const dannan::NodeConfig& node);

}  // namespace aonbharr::node
