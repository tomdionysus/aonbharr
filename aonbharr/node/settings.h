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
//   storage.data.replicas (default 3, Dagda's; at least 1): the members each file's bytes are kept
//     on, every one of them when there are fewer. An upload is acknowledged on a majority of them. It
//     is the same on every member, and read at start: a cluster is given a new one by restarting its
//     members one after another, and repair then brings what is stored up to it.
//   https.listen.address, https.listen.port (default 443), https.tls.certificate, https.tls.key:
//     the HTTPS listener, named as Dannan's helper names every listener.
//   operations.listen.address (default 127.0.0.1), operations.listen.port (default 8443), operations.tls.certificate,
//     operations.tls.key: the listener of /health and /api/v1/, apart from the tenants' files so
//     that it takes no path from them.
//   https.tls.ca, operations.tls.ca: the helper's, and refused when given (aonbharr/node/listeners.h).
//   The relaxation loopback.plain's refusal, in the helper's section tls.relaxations (default no):
//     whether a listener on a loopback address with no certificate is refused rather than serving
//     plain HTTP behind a TLS front on the same host (aonbharr/node/listeners.h).
//   The relaxations issuer.groups and issuer.peer, in the same section (default no): whether a
//     classical key exchange, or a classical certificate, is refused of an issuer (aonbharr/node/issuers.h).
//   http.header_line_bytes (default 8192, nginx's large_client_header_buffers line): the longest
//     request target, Content-Type, Cache-Control and digest field taken, past it 414 or 400; the
//     same bound reads tenant.cache. Never past Dagda's tree key bound, as a path is a key.
//   http.header_bytes (default Dannan's, 64 KiB, past nginx's four such lines): the request head's
//     bytes at most, past it 431; never under http.header_line_bytes.
//   uploads.writing_max (default 4, at least 1): the uploads whose objects are in memory at once
//     while written (law 4); the rest wait on disk in order, so it refuses none.
//   admin.page_max (default 1000, at least 1): the most items one page of an admin listing holds; a
//     larger limit is cut to it, and the default page (100) is never over it.
//   admin.listing_visits (default 100000, at least 1): the entries one page of a listing visits at
//     most, so that a page over many entries a filter skips still ends (law 4) and gives a cursor.
//   admin.body_bytes (default 1 MiB, at least 1): a tenant write's body at most, past it 413.
//   admin.write_deadline (seconds, default 30, at least 1): how long a tenant write waits for every
//     member to hold it before it is answered 503, its outcome to be learned with GET.
//   admin.deadline_ms (milliseconds, default Dannan's, 30000, at least 1): an admin request's time, a
//     tenant write's apart; past it 503.
//   admin.transfer_ms (milliseconds, default Dannan's, 30000, at least 1): what an admin request's body
//     and answer may take on the wire past its deadline, a tenant write's too; raised for slow clients.
//   admin.tokens: the bearer tokens the admin API resolves, for programs only, as Dannan's admin kit
//     has them ([{subject, name, sha3_256, scopes}], made by `dannan-admin token`); from the file and
//     secrets.yaml alone, and read again at a reload. None: every request that needs a caller is 401.
//   admin.origins: the origins a browser may call the admin API from (CORS); none by default.
//   admin.issuers: the Lugh issuers whose access tokens the admin API takes beside admin.tokens, each an
//     https:// URL exactly as its tokens' `iss` has it; none by default. A token is for the audience
//     `aonbharr`. While an issuer's keys are not read, its tokens are answered 503.
//   admin.issuer_ca: the PEM file of roots the issuers' certificates chain to; the system's by default.
//     Refused without an issuer.
//   admin.web: the directory of the console's plugin as built (aonbharr/node/admin.h); none by
//     default, and then no module is served.
//   spool.path (default "spool" under the node's state directory), spool.limit (default 1 GiB),
//     spool.principal_limit (default 256 MiB, or the limit if that is less): where uploads wait, and
//     the most they hold, in all and for one principal. Neither may be under one whole upload.
//   tenants.bytes (default 256 MiB): the most bytes the tenants' records hold, keys included, and
//     never under one record. Past it the earlier snapshot stays in force and the node is not ready.
//   tenant.id, tenant.hosts, tenant.entries_max, tenant.upload_max, tenant.key (default "first"):
//     the tenant `aonbharrd add-tenant` leaves for the daemon, and the id of its upload key. All but
//     the key's id may be given to set-tenant, the hosts whole.
//   tenant.durability (persisted, replicated or durable, default replicated; never empty): when an upload to the
//     tenant is acknowledged (names/tenant.h), for add-tenant and set-tenant.
//   tenant.index, tenant.fallback, tenant.fallback_except, tenant.cache (as Cache-Control has it), and one for each
//     header a tenant may set, named after it (tenant.content_security_policy): what `aonbharrd
//     set-tenant` changes of the tenant tenant.id, an empty value clearing it, and what add-tenant
//     may give a new one. The daemon itself reads no setting of a tenant.
//
// The Dagda store is the stack's (its state in "dagda" under the node's state directory, its key
// domain v1's, derived from the cluster key file loaded as version 1, heads on). Every refusal is a dannan::config::ConfigError naming
// the key, so a setting that cannot be used stops the start (exit 2).

#include <chrono>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_change.h"
#include "aonbharr/names/tenant_intake.h"
#include "aonbharr/names/tenant_loader.h"
#include "aonbharr/serve/admin_api.h"
#include "aonbharr/serve/field_text.h"
#include "aonbharr/serve/new_tenant.h"
#include "aonbharr/serve/spool.h"
#include "aonbharr/serve/uploads.h"
#include "dagda/domain/storage_key.h"
#include "dagda/node.h"
#include "dannan/config/config.h"
#include "dannan/crypto/ports.h"
#include "dannan/crypto/relaxation.h"
#include "dannan/http/server.h"
#include "dannan/identity/node_id.h"
#include "dannan/node.h"
#include "dannan/storage/file_system.h"
#include "dannan/supervise/node_program.h"

namespace aonbharr::node {

inline constexpr std::string_view settings_prefix = "AONBHARR";
// Read when no file is named and it exists.
inline constexpr const char* default_config = "/etc/aonbharr/config.yaml";
inline constexpr uint16_t https_default_port = 443;
// Loopback, so that it is reached from outside the node only where an operator says so.
inline constexpr const char* operations_default_address = "127.0.0.1";
inline constexpr uint16_t operations_default_port = 8443;
// How much longer than the write itself its route waits, so that the write's own answer is the one given.
inline constexpr std::chrono::seconds admin_write_grace{5};
// The kit adds its two times to one another and to the clock, which counts nanoseconds in 64 bits.
inline constexpr std::chrono::milliseconds admin_wait_most{std::numeric_limits<int64_t>::max() / 4'000'000};
inline constexpr uint64_t spool_default_bytes = uint64_t{1} << 30;
inline constexpr uint64_t spool_principal_default_bytes = uint64_t{256} << 20;

struct NodeSettings {
  dannan::supervise::ListenerSettings https;
  dannan::supervise::ListenerSettings operations;
  // Plain HTTP on a loopback listener with no certificate.
  dannan::crypto::Relaxation plain_loopback;
  // What a call to an issuer may use past the suite (aonbharr/node/issuers.h).
  dannan::crypto::Relaxation issuer_groups;
  dannan::crypto::Relaxation issuer_peer;
  std::size_t header_line_bytes = serve::header_line_default_bytes;
  std::size_t header_bytes = dannan::http::ServerOptions{}.header_bytes;
  std::size_t writing_max = serve::UploadsOptions{}.writing_max;
  serve::AdminOptions admin;
  std::chrono::milliseconds write_deadline = names::TenantIntakeOptions{}.request_deadline;
  std::chrono::milliseconds admin_deadline = dannan::admin::ApiOptions{}.deadline;
  std::chrono::milliseconds admin_transfer = dannan::admin::ApiOptions{}.transfer;
  std::vector<std::string> admin_origins;
  std::vector<std::string> admin_issuers;
  std::optional<dannan::storage::Path> admin_issuer_ca;
  std::optional<dannan::storage::Path> admin_web;
};

// Adds Aonbharr's own settings to the helper's reader.
void add_settings(dannan::config::Reader& reader);

// The reader the node-program helper reads aonbharrd's command line with: Dannan's program settings
// and Aonbharr's, under its prefix, its variables read from `environment`.
dannan::config::Reader program_reader(const dannan::config::Environment& environment);

// Aonbharr's rule for a node, after Dannan's: a state directory; a cluster key, from which the
// store's key is derived; and key custody, whose key the store's ledgers are kept under.
void require_node(const dannan::config::Settings& settings, const dannan::NodeConfig& node);

// Aonbharr's settings, checked.
NodeSettings node_settings(const dannan::config::Settings& settings);

// The node's Dagda store, as the header says.
dagda::NodeOptions store_options(const dannan::config::Settings& settings, const dannan::NodeConfig& node);

// The store's key: domain v1's, from the cluster key file (cluster.key) loaded as version 1, the
// file read through `files`, `sha256` and `hkdf_sha256` its hash and KDF (the Dagda bridge, until
// Dagda's v20 cut re-seals under the version 2 key). Throws ConfigError naming cluster.key when it
// is not given or cannot be read. Waits on the state device.
std::shared_ptr<const dagda::domain::StorageKey> store_key(const dannan::config::Settings& settings, dannan::storage::FileSystem& files,
                                                           const dannan::crypto::Hash& sha256, std::shared_ptr<const dannan::crypto::Kdf> hkdf_sha256);

// The spool uploads wait in, as the header says; `extent_bytes` is the store's, the largest upload.
serve::SpoolOptions spool_options(const dannan::config::Settings& settings, const dannan::NodeConfig& node, uint64_t extent_bytes);

names::TenantLoaderOptions tenant_loader_options(const dannan::config::Settings& settings);

// http.header_line_bytes, as the header says.
std::size_t header_line_bytes(const dannan::config::Settings& settings);

// The tenant add-tenant was asked for. Its bounds have no default: a bound of nothing would refuse
// every upload.
serve::NewTenant new_tenant(const dannan::config::Settings& settings);

// The setting of one of names::security_headers: "tenant." and its name, `_` for `-`. Any other name
// a tenant may set is an item of tenant.headers.
std::string header_setting(std::string_view name);

struct AskedChange {
  std::string id;
  names::TenantChange change;  // `left` is the caller's to say
};

// The change set-tenant was asked for. Refuses one of nothing, no hosts, and the key it cannot change.
AskedChange tenant_change(const dannan::config::Settings& settings);

// The member stand-down was asked for (node/stand_down.h): stand_down.member, a node id.
dannan::identity::NodeId stand_down_member(const dannan::config::Settings& settings);

}  // namespace aonbharr::node
