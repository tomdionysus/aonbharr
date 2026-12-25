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

#include "aonbharr/names/path.h"
#include "aonbharr/node/admin.h"
#include "aonbharr/node/issuers.h"
#include "aonbharr/node/listeners.h"
#include "aonbharr/serve/cache_control.h"
#include "aonbharr/serve/field_text.h"
#include "dannan/identity/cluster_key.h"

namespace aonbharr::node {

namespace config = dannan::config;
using Kind = config::Setting::Kind;

namespace {

constexpr const char* id_rule = "lower-case letters, digits and inner hyphens, at most 63";

// Dannan's docs/config.md rule: `.` and `_` become `-` in a flag and `_` in a variable.
config::Setting tenant_setting(const std::string& key, Kind kind, const std::string& what) {
  std::string flag = "--" + key;
  std::string variable = std::string(settings_prefix) + "_" + key;
  for (char& c : flag)
    if (c == '.' || c == '_') c = '-';
  for (char& c : variable) {
    if (c == '.') c = '_';
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  }
  return {key, kind, flag, variable, what};
}

std::string tenant_id(const config::Settings& settings, const char* what) {
  const auto id = settings.text("tenant.id");
  if (!id) throw config::ConfigError(std::string("tenant.id is required: ") + what);
  if (!names::is_tenant_id(*id)) throw settings.refuse("tenant.id", id_rule);
  return *id;
}

// Refuses, by its setting, a field no record could carry.
void require_alone(const std::string& key, const names::TenantChange& field) {
  try {
    (void)names::encode(field);
  } catch (const names::BadTenant& bad) {
    throw config::ConfigError(key + " cannot be used: " + bad.what());
  }
}

// `Name: value`, the name in any case, the colon's whitespace dropped (RFC 9110 5.6.3); `Name:`
// alone is the header taken away. The name and value are the record's to judge.
names::TenantHeader by_name(const std::string& item) {
  const auto colon = item.find(':');
  if (colon == std::string::npos) throw config::ConfigError("tenant.headers cannot be used: an item without a colon");
  names::TenantHeader header;
  header.name = item.substr(0, colon);
  for (char& c : header.name)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  if (!names::is_tenant_header_name(header.name))
    throw config::ConfigError("tenant.headers cannot be used: a name outside RFC 9110's token, or one HTTP answers for");
  std::size_t at = colon + 1;
  while (at < item.size() && (item[at] == ' ' || item[at] == '\t')) ++at;
  header.value = item.substr(at);
  return header;
}

// Whether `issuer` is an issuer's identifier as its tokens may name it: https, a host, and no query or
// fragment (OpenID Connect Discovery 1.0, 3). Lugh's client reads the rest of it.
bool is_issuer(const std::string& issuer) {
  constexpr std::string_view scheme = "https://";
  if (issuer.compare(0, scheme.size(), scheme) != 0 || issuer.size() == scheme.size()) return false;
  if (issuer[scheme.size()] == '/' || issuer[scheme.size()] == ':') return false;
  return std::none_of(issuer.begin(), issuer.end(), [](unsigned char c) { return c <= ' ' || c >= 0x7f || c == '?' || c == '#'; });
}

// tenant.hosts in the record's order, each once; empty when it is not given.
std::vector<std::string> tenant_hosts(const config::Settings& settings) {
  auto hosts = settings.list("tenant.hosts");
  for (const auto& host : hosts)
    if (!names::is_host(host)) throw config::ConfigError("tenant.hosts holds what is not a lower-case host name, or one after \"*.\"");
  std::sort(hosts.begin(), hosts.end());
  hosts.erase(std::unique(hosts.begin(), hosts.end()), hosts.end());
  return hosts;
}

std::optional<uint64_t> tenant_bound(const config::Settings& settings, const char* key) {
  const auto given = settings.number(key, 1, std::numeric_limits<int64_t>::max());
  if (!given) return std::nullopt;
  return static_cast<uint64_t>(*given);
}

// The fields add-tenant and set-tenant share, each checked alone; none named is an empty change.
names::TenantChange shared_fields(const config::Settings& settings) {
  names::TenantChange out;
  if (const auto fallback = settings.text("tenant.fallback")) {
    names::TenantChange field;
    out.fallback = field.fallback = *fallback;
    require_alone("tenant.fallback", field);
  }
  if (settings.find("tenant.fallback_except")) {
    auto except = settings.list("tenant.fallback_except");
    if (except.size() == 1 && except.front().empty()) except.clear();  // given as nothing: none
    std::sort(except.begin(), except.end());
    except.erase(std::unique(except.begin(), except.end()), except.end());
    names::TenantChange field;
    out.fallback_except = field.fallback_except = std::move(except);
    require_alone("tenant.fallback_except", field);
  }
  if (const auto cache = settings.text("tenant.cache")) {
    const auto asked = serve::read_cache_control({*cache}, header_line_bytes(settings));
    if (!asked.refused.empty()) throw config::ConfigError("tenant.cache cannot be used: " + asked.refused);
    out.cache = asked.policy.value_or(names::CachePolicy{});
  }
  if (const auto index = settings.text("tenant.index")) {
    names::TenantChange field;
    out.index = field.index = *index;
    require_alone("tenant.index", field);
  }
  if (const auto durability = settings.text("tenant.durability")) {
    if (*durability == "replicated")
      out.durability = names::Durability::replicated;
    else if (*durability == "durable")
      out.durability = names::Durability::durable;
    else
      throw settings.refuse("tenant.durability", "replicated or durable");
  }
  for (const auto name : names::security_headers) {
    const auto key = header_setting(name);
    const auto value = settings.text(key);
    if (!value) continue;
    names::TenantChange field;
    field.headers = {{std::string(name), *value}};
    require_alone(key, field);
    out.headers.push_back(std::move(field.headers.front()));
  }
  if (settings.find("tenant.headers")) {
    for (const auto& item : settings.list("tenant.headers")) {
      names::TenantChange field;
      field.headers = {by_name(item)};
      require_alone("tenant.headers", field);
      for (const auto& held : out.headers)
        if (held.name == field.headers.front().name) throw config::ConfigError("tenant.headers cannot be used: " + held.name + " is given twice");
      out.headers.push_back(std::move(field.headers.front()));
    }
  }
  std::sort(out.headers.begin(), out.headers.end(), [](const names::TenantHeader& a, const names::TenantHeader& b) { return a.name < b.name; });
  if (out.fallback && out.fallback->empty() && out.fallback_except && !out.fallback_except->empty())
    throw config::ConfigError("tenant.fallback_except needs a fallback, and tenant.fallback is given as none");
  return out;
}

}  // namespace

std::string header_setting(std::string_view name) {
  std::string key = "tenant.";
  for (const char c : name) key += c == '-' ? '_' : c;
  return key;
}

// Each flag and variable is made from its key by Dannan's docs/config.md rule.
void add_settings(config::Reader& reader) {
  reader.settings.push_back(
      {"storage.data.path", Kind::value, "--storage-data-path", "AONBHARR_STORAGE_DATA_PATH", "the store's DATA directory, where files' bytes live"});
  reader.settings.push_back(
      {"storage.data.limit", Kind::value, "--storage-data-limit", "AONBHARR_STORAGE_DATA_LIMIT", "the most bytes the DATA directory holds"});
  reader.settings.push_back({"storage.data.reserve_free", Kind::value, "--storage-data-reserve-free", "AONBHARR_STORAGE_DATA_RESERVE_FREE",
                             "free bytes the DATA directory's filesystem keeps"});
  reader.settings.push_back({"storage.data.replicas", Kind::value, "--storage-data-replicas", "AONBHARR_STORAGE_DATA_REPLICAS",
                             "the members each file's bytes are kept on, the same on every member (default 3)"});
  dannan::supervise::add_listener_settings(reader, std::string(settings_prefix), "https", https_default_port);
  dannan::supervise::add_listener_settings(reader, std::string(settings_prefix), "operations", operations_default_port);
  dannan::supervise::add_relaxation_setting(reader, std::string(settings_prefix), plain_loopback, plain_loopback_allows);
  dannan::supervise::add_relaxation_setting(reader, std::string(settings_prefix), issuer_groups, issuer_groups_allows);
  dannan::supervise::add_relaxation_setting(reader, std::string(settings_prefix), issuer_peer, issuer_peer_allows);
  reader.settings.push_back({"http.header_line_bytes", Kind::value, "--http-header-line-bytes", "AONBHARR_HTTP_HEADER_LINE_BYTES",
                             "the longest request line or header line stored or keyed (default 8192)"});
  reader.settings.push_back({"http.header_bytes", Kind::value, "--http-header-bytes", "AONBHARR_HTTP_HEADER_BYTES",
                             "the request head's bytes at most, never under http.header_line_bytes (default 65536)"});
  reader.settings.push_back({"uploads.writing_max", Kind::value, "--uploads-writing-max", "AONBHARR_UPLOADS_WRITING_MAX",
                             "the uploads whose objects are in memory at once while written; the rest wait on disk (default 4)"});
  reader.settings.push_back(
      {"admin.page_max", Kind::value, "--admin-page-max", "AONBHARR_ADMIN_PAGE_MAX", "the most items one page of an admin listing holds (default 1000)"});
  reader.settings.push_back({"admin.listing_visits", Kind::value, "--admin-listing-visits", "AONBHARR_ADMIN_LISTING_VISITS",
                             "the entries one page of an admin listing visits at most (default 100000)"});
  reader.settings.push_back(
      {"admin.body_bytes", Kind::value, "--admin-body-bytes", "AONBHARR_ADMIN_BODY_BYTES", "a tenant write's body at most, past it 413 (default 1 MiB)"});
  reader.settings.push_back({"admin.write_deadline", Kind::value, "--admin-write-deadline", "AONBHARR_ADMIN_WRITE_DEADLINE",
                             "seconds a tenant write waits for every member to hold it (default 30)"});
  reader.settings.push_back({"admin.deadline_ms", Kind::value, "--admin-deadline-ms", "AONBHARR_ADMIN_DEADLINE_MS",
                             "milliseconds an admin request other than a tenant write may take (default 30000)"});
  reader.settings.push_back({"admin.transfer_ms", Kind::value, "--admin-transfer-ms", "AONBHARR_ADMIN_TRANSFER_MS",
                             "milliseconds an admin request's body and answer may take on the wire besides (default 30000)"});
  reader.settings.push_back({"admin.tokens", Kind::node, "", "", "the admin API's bearer tokens, for programs: [{subject, name, sha3_256, scopes}]"});
  reader.settings.push_back(
      {"admin.origins", Kind::list, "--admin-origins", "AONBHARR_ADMIN_ORIGINS", "the origins a browser may call the admin API from (default none)"});
  reader.settings.push_back({"admin.issuers", Kind::list, "--admin-issuers", "AONBHARR_ADMIN_ISSUERS",
                             "the Lugh issuers whose tokens the admin API takes, each as its tokens name it (default none)"});
  reader.settings.push_back({"admin.issuer_ca", Kind::value, "--admin-issuer-ca", "AONBHARR_ADMIN_ISSUER_CA",
                             "the PEM file of roots the issuers' certificates chain to (default the system's)"});
  reader.settings.push_back({"admin.web", Kind::value, "--admin-web", "AONBHARR_ADMIN_WEB", "the directory of the console's plugin as built"});
  reader.settings.push_back({"spool.path", Kind::value, "--spool-path", "AONBHARR_SPOOL_PATH", "the directory uploads wait in, the spool's alone"});
  reader.settings.push_back({"spool.limit", Kind::value, "--spool-limit", "AONBHARR_SPOOL_LIMIT", "the most bytes uploads hold in the spool"});
  reader.settings.push_back({"spool.principal_limit", Kind::value, "--spool-principal-limit", "AONBHARR_SPOOL_PRINCIPAL_LIMIT",
                             "the most bytes one principal's uploads hold in the spool"});
  reader.settings.push_back(
      {"tenants.bytes", Kind::value, "--tenants-bytes", "AONBHARR_TENANTS_BYTES", "the most bytes the tenants' records hold, keys included (default 256 MiB)"});
  reader.settings.push_back({"tenant.id", Kind::value, "--tenant-id", "AONBHARR_TENANT_ID", "add-tenant, set-tenant: the tenant's id"});
  reader.settings.push_back(
      {"stand_down.member", Kind::value, "--stand-down-member", "AONBHARR_STAND_DOWN_MEMBER", "stand-down: the node id of the member that has gone"});
  reader.settings.push_back(
      {"tenant.hosts", Kind::list, "--tenant-hosts", "AONBHARR_TENANT_HOSTS", "add-tenant, set-tenant: the host names it answers, all of them"});
  reader.settings.push_back(
      {"tenant.entries_max", Kind::value, "--tenant-entries-max", "AONBHARR_TENANT_ENTRIES_MAX", "add-tenant, set-tenant: the most paths it holds"});
  reader.settings.push_back({"tenant.upload_max", Kind::value, "--tenant-upload-max", "AONBHARR_TENANT_UPLOAD_MAX",
                             "add-tenant, set-tenant: the most bytes one upload to it carries"});
  reader.settings.push_back({"tenant.key", Kind::value, "--tenant-key", "AONBHARR_TENANT_KEY", "add-tenant: the id of its upload key (default first)"});
  reader.settings.push_back(tenant_setting("tenant.fallback", Kind::value, "add-tenant, set-tenant: the file that answers for a path with none"));
  reader.settings.push_back(tenant_setting("tenant.fallback_except", Kind::list, "add-tenant, set-tenant: the path prefixes the fallback does not answer for"));
  reader.settings.push_back(tenant_setting("tenant.index", Kind::value, "add-tenant, set-tenant: the file name that answers for a path ending in /"));
  reader.settings.push_back(tenant_setting("tenant.cache", Kind::value, "add-tenant, set-tenant: the Cache-Control of files uploaded without one"));
  reader.settings.push_back(
      tenant_setting("tenant.durability", Kind::value,
                     "add-tenant, set-tenant: replicated, a majority of a file's copies on disk, or durable, every live member's too (default replicated)"));
  for (const auto name : names::security_headers)
    reader.settings.push_back(tenant_setting(header_setting(name), Kind::value, "add-tenant, set-tenant: the " + std::string(name) + " of every answer"));
  // A value may hold a comma, which a variable would split on: from YAML or the repeated flag alone.
  reader.settings.push_back({"tenant.headers", Kind::list, "--tenant-headers", "", "add-tenant, set-tenant: more headers of every answer, as Name: value"});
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
  if (!node.custody)
    throw config::ConfigError("cluster.custody.passphrase_env or cluster.custody.credential is required: the store keeps its ledgers under the node's own key");
}

NodeSettings node_settings(const config::Settings& settings) {
  NodeSettings out;
  out.https = dannan::supervise::listener_settings(settings, "https", https_default_port);
  out.operations = dannan::supervise::listener_settings(settings, "operations", operations_default_port);
  if (out.operations.address.empty()) out.operations.address = operations_default_address;
  out.plain_loopback = dannan::supervise::relaxation_setting(settings, plain_loopback, plain_loopback_allows);
  out.issuer_groups = dannan::supervise::relaxation_setting(settings, issuer_groups, issuer_groups_allows);
  out.issuer_peer = dannan::supervise::relaxation_setting(settings, issuer_peer, issuer_peer_allows);
  out.header_line_bytes = header_line_bytes(settings);
  constexpr int64_t most = std::numeric_limits<int64_t>::max();
  if (const auto head = settings.number("http.header_bytes", 1, most)) {
    // A head that cannot hold one whole line would refuse what the line takes.
    if (static_cast<uint64_t>(*head) < out.header_line_bytes)
      throw config::ConfigError("http.header_bytes cannot be under http.header_line_bytes (" + std::to_string(out.header_line_bytes) + ")");
    out.header_bytes = static_cast<std::size_t>(*head);
  } else if (out.header_bytes < out.header_line_bytes) {
    out.header_bytes = out.header_line_bytes;
  }
  if (const auto writing = settings.number("uploads.writing_max", 1, most)) out.writing_max = static_cast<std::size_t>(*writing);
  if (const auto page = settings.number("admin.page_max", 1, most)) {
    out.admin.bounds.limit_max = static_cast<std::size_t>(*page);
    out.admin.bounds.limit_default = std::min(out.admin.bounds.limit_default, out.admin.bounds.limit_max);
  }
  if (const auto visits = settings.number("admin.listing_visits", 1, most)) out.admin.listing_visits = static_cast<std::size_t>(*visits);
  if (const auto body = settings.number("admin.body_bytes", 1, most)) out.admin.body_bytes = *body;
  // In milliseconds, and with the grace, the deadline must fit a signed count.
  if (const auto seconds = settings.number("admin.write_deadline", 1, most / 1000 - admin_write_grace.count()))
    out.write_deadline = std::chrono::seconds(*seconds);
  out.admin.write_wait = out.write_deadline + admin_write_grace;
  if (const auto wait = settings.number("admin.deadline_ms", 1, admin_wait_most.count())) out.admin_deadline = std::chrono::milliseconds(*wait);
  if (const auto wait = settings.number("admin.transfer_ms", 1, admin_wait_most.count())) out.admin_transfer = std::chrono::milliseconds(*wait);
  out.admin_origins = settings.list("admin.origins");
  out.admin_issuers = settings.list("admin.issuers");
  for (const auto& issuer : out.admin_issuers)
    if (!is_issuer(issuer)) throw config::ConfigError("admin.issuers holds what is not an https:// URL with a host and no query or fragment");
  out.admin_issuer_ca = settings.path_of("admin.issuer_ca");
  if (out.admin_issuer_ca && out.admin_issuers.empty()) throw config::ConfigError("admin.issuer_ca is given and admin.issuers is not");
  out.admin_web = settings.path_of("admin.web");
  (void)admin_tokens(settings);  // a token that cannot be used stops the start
  return out;
}

dagda::NodeOptions store_options(const config::Settings& settings, const dannan::NodeConfig& node) {
  require_node(settings, node);
  dagda::NodeOptions out;
  out.state = node.state_path / "dagda";
  out.heads = true;
  constexpr int64_t most = std::numeric_limits<int64_t>::max();
  const auto path = settings.path_of("storage.data.path");
  const auto limit = settings.number("storage.data.limit", 1, most);
  const auto reserve = settings.number("storage.data.reserve_free", 0, most);
  if (!path) throw config::ConfigError("storage.data.path is required: files' bytes live in the store's DATA directory");
  if (!limit) throw config::ConfigError("storage.data.limit is required with storage.data.path");
  out.pool.backends.push_back({*path, static_cast<uint64_t>(*limit), static_cast<uint64_t>(reserve.value_or(0))});
  if (const auto replicas = settings.number("storage.data.replicas", 1, most)) out.store.replication = static_cast<std::size_t>(*replicas);
  return out;
}

std::shared_ptr<const dagda::domain::StorageKey> store_key(const config::Settings& settings, dannan::storage::FileSystem& files,
                                                           const dannan::crypto::Hash& sha256, std::shared_ptr<const dannan::crypto::Kdf> hkdf_sha256) {
  const auto path = settings.path_of("cluster.key");
  if (!path) throw config::ConfigError("cluster.key is required: the store's key is derived from it");
  try {
    const auto v1 = dannan::identity::load_cluster_key(files, *path, sha256, std::move(hkdf_sha256), dannan::identity::cluster_key_v1);
    return std::make_shared<const dagda::domain::StorageKey>(v1.derive(dagda::domain::storage_key_label_v1, 32));
  } catch (const std::runtime_error& error) {
    throw config::ConfigError("cluster.key cannot be used: " + std::string(error.what()));
  }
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

// A bound under one record would refuse a tenant the records may carry.
names::TenantLoaderOptions tenant_loader_options(const config::Settings& settings) {
  constexpr uint64_t most = std::numeric_limits<int64_t>::max();
  names::TenantLoaderOptions out;
  if (const auto given = settings.number("tenants.bytes", names::tenant_max_bytes, most)) out.tenants_bytes = static_cast<uint64_t>(*given);
  return out;
}

// A target's path is a key Dagda keeps, so the line never passes its tree key bound.
std::size_t header_line_bytes(const config::Settings& settings) {
  const auto given = settings.number("http.header_line_bytes", 1, std::numeric_limits<int64_t>::max());
  if (!given) return serve::header_line_default_bytes;
  if (static_cast<uint64_t>(*given) > names::path_max_bytes)
    throw config::ConfigError("http.header_line_bytes cannot be past " + std::to_string(names::path_max_bytes) +
                              ", Dagda's tree key bound, as a request's path is a key it keeps");
  return static_cast<std::size_t>(*given);
}

serve::NewTenant new_tenant(const config::Settings& settings) {
  const auto required = [&settings](const char* key, const char* what) {
    const auto given = tenant_bound(settings, key);
    if (!given) throw config::ConfigError(std::string(key) + " is required: " + what);
    return *given;
  };
  serve::NewTenant out;
  out.id = tenant_id(settings, "the new tenant's id");
  out.key_id = settings.text("tenant.key").value_or("first");
  if (!names::is_tenant_id(out.key_id)) throw settings.refuse("tenant.key", id_rule);
  out.tenant.hosts = tenant_hosts(settings);
  if (out.tenant.hosts.empty()) throw config::ConfigError("tenant.hosts is required: the host names the tenant answers");
  out.tenant.entries_max = required("tenant.entries_max", "the most paths the tenant holds");
  out.tenant.upload_max = required("tenant.upload_max", "the most bytes one upload carries");
  const auto shared = shared_fields(settings);
  if (shared.fallback_except && !shared.fallback_except->empty() && !shared.fallback) throw config::ConfigError("tenant.fallback_except needs tenant.fallback");
  out.tenant = names::applied(shared, std::move(out.tenant));
  return out;
}

AskedChange tenant_change(const config::Settings& settings) {
  AskedChange out;
  out.id = tenant_id(settings, "the tenant to change");
  // Passed over in silence, it would be thought changed.
  if (settings.find("tenant.key")) throw config::ConfigError("tenant.key is not changed by set-tenant");
  out.change = shared_fields(settings);
  if (settings.find("tenant.hosts")) {
    auto hosts = tenant_hosts(settings);
    if (hosts.empty()) throw config::ConfigError("tenant.hosts cannot be cleared: a tenant answers at least one host name");
    names::TenantChange field;
    out.change.hosts = field.hosts = std::move(hosts);
    require_alone("tenant.hosts", field);
  }
  out.change.entries_max = tenant_bound(settings, "tenant.entries_max");
  out.change.upload_max = tenant_bound(settings, "tenant.upload_max");
  if (names::changed_fields(out.change).empty()) throw config::ConfigError("set-tenant is given nothing to change: name a setting, empty to clear it");
  return out;
}

dannan::identity::NodeId stand_down_member(const config::Settings& settings) {
  const auto text = settings.text("stand_down.member");
  if (!text) throw config::ConfigError("stand_down.member is required: the node id of the member that has gone");
  const auto member = dannan::identity::NodeId::parse(*text);
  if (!member) throw settings.refuse("stand_down.member", "a node id, as the node's status names it");
  return *member;
}

}  // namespace aonbharr::node
