//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// aonbharrd's own settings (node/settings.h), read as the node-program helper reads them, in the
// stack's pattern (Dannan's docs/config.md): each setting's flag and AONBHARR_ variable are made
// from its key; variables come from the Environment port, never the test process's; the store's
// DATA directory is required, since files' bytes live there; a node needs its state and the
// cluster key, from which the store's key is derived; the HTTPS listener is Dannan's, port 443
// unless given; the operations listener is another (the namespace note's "Operating"); the spool is
// bounded per principal and overall, in the node's spool directory (spec 5.4). What set-tenant changes
// is the note's "A single-page app", "Changing a tenant".

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/path.h"
#include "aonbharr/node/settings.h"
#include "dannan/crypto/openssl/adapters.h"
#include "dannan/identity/durable_file.h"
#include "dannan/test/fixtures/sim/disk.h"

namespace aonbharr::node {
namespace {

namespace config = dannan::config;

// The environment as a test gives it: only these variables.
class FakeEnvironment : public config::Environment {
 public:
  explicit FakeEnvironment(std::map<std::string, std::string> variables) : _variables(std::move(variables)) {}
  std::optional<std::string> get(const std::string& name) const override {
    const auto found = _variables.find(name);
    if (found == _variables.end()) return std::nullopt;
    return found->second;
  }

 private:
  std::map<std::string, std::string> _variables;
};

config::Settings read(const std::vector<std::string>& arguments, const config::Environment& environment) {
  auto reader = program_reader(environment);
  reader.default_path.clear();
  return reader.read(arguments);
}

config::Settings read(const std::vector<std::string>& arguments) { return read(arguments, FakeEnvironment({})); }

dannan::NodeConfig a_node() {
  dannan::NodeConfig node;
  node.state_path = "/var/lib/aonbharr";
  node.custody = dannan::identity::KeySource::systemd_credential("aonbharr", "/run/credentials/aonbharr.service");
  return node;
}

const std::vector<std::string> keyed{"--cluster-key", std::string(64, 'a')};

std::vector<std::string> with(std::vector<std::string> more) {
  auto out = keyed;
  out.insert(out.end(), more.begin(), more.end());
  return out;
}

const config::Setting* declared(const config::Reader& reader, const std::string& key) {
  for (const auto& setting : reader.settings)
    if (setting.key == key) return &setting;
  return nullptr;
}

TEST(NodeSettings, EachFlagAndVariableIsMadeFromItsKey) {
  const FakeEnvironment none({});
  const auto reader = program_reader(none);
  const std::vector<std::pair<std::string, std::pair<std::string, std::string>>> expected{
      {"storage.data.path", {"--storage-data-path", "AONBHARR_STORAGE_DATA_PATH"}},
      {"storage.data.limit", {"--storage-data-limit", "AONBHARR_STORAGE_DATA_LIMIT"}},
      {"storage.data.reserve_free", {"--storage-data-reserve-free", "AONBHARR_STORAGE_DATA_RESERVE_FREE"}},
      {"storage.data.replicas", {"--storage-data-replicas", "AONBHARR_STORAGE_DATA_REPLICAS"}},
      {"https.listen.port", {"--https-listen-port", "AONBHARR_HTTPS_LISTEN_PORT"}},
      {"operations.listen.port", {"--operations-listen-port", "AONBHARR_OPERATIONS_LISTEN_PORT"}},
      {"spool.path", {"--spool-path", "AONBHARR_SPOOL_PATH"}},
      {"http.header_line_bytes", {"--http-header-line-bytes", "AONBHARR_HTTP_HEADER_LINE_BYTES"}},
      {"http.header_bytes", {"--http-header-bytes", "AONBHARR_HTTP_HEADER_BYTES"}},
      {"uploads.writing_max", {"--uploads-writing-max", "AONBHARR_UPLOADS_WRITING_MAX"}},
      {"admin.page_max", {"--admin-page-max", "AONBHARR_ADMIN_PAGE_MAX"}},
      {"admin.listing_visits", {"--admin-listing-visits", "AONBHARR_ADMIN_LISTING_VISITS"}},
      {"admin.body_bytes", {"--admin-body-bytes", "AONBHARR_ADMIN_BODY_BYTES"}},
      {"admin.write_deadline", {"--admin-write-deadline", "AONBHARR_ADMIN_WRITE_DEADLINE"}},
      {"admin.deadline_ms", {"--admin-deadline-ms", "AONBHARR_ADMIN_DEADLINE_MS"}},
      {"admin.transfer_ms", {"--admin-transfer-ms", "AONBHARR_ADMIN_TRANSFER_MS"}},
      {"admin.origins", {"--admin-origins", "AONBHARR_ADMIN_ORIGINS"}},
      {"admin.issuers", {"--admin-issuers", "AONBHARR_ADMIN_ISSUERS"}},
      {"admin.issuer_ca", {"--admin-issuer-ca", "AONBHARR_ADMIN_ISSUER_CA"}},
      {"admin.web", {"--admin-web", "AONBHARR_ADMIN_WEB"}},
      {"spool.limit", {"--spool-limit", "AONBHARR_SPOOL_LIMIT"}},
      {"spool.principal_limit", {"--spool-principal-limit", "AONBHARR_SPOOL_PRINCIPAL_LIMIT"}},
      {"tenant.id", {"--tenant-id", "AONBHARR_TENANT_ID"}},
      {"tenant.hosts", {"--tenant-hosts", "AONBHARR_TENANT_HOSTS"}},
      {"tenant.entries_max", {"--tenant-entries-max", "AONBHARR_TENANT_ENTRIES_MAX"}},
      {"tenant.upload_max", {"--tenant-upload-max", "AONBHARR_TENANT_UPLOAD_MAX"}},
      {"tenant.key", {"--tenant-key", "AONBHARR_TENANT_KEY"}},
      {"tenant.fallback", {"--tenant-fallback", "AONBHARR_TENANT_FALLBACK"}},
      {"tenant.fallback_except", {"--tenant-fallback-except", "AONBHARR_TENANT_FALLBACK_EXCEPT"}},
      {"tenant.cache", {"--tenant-cache", "AONBHARR_TENANT_CACHE"}},
      {"tenant.durability", {"--tenant-durability", "AONBHARR_TENANT_DURABILITY"}},
      {"tenant.content_security_policy", {"--tenant-content-security-policy", "AONBHARR_TENANT_CONTENT_SECURITY_POLICY"}},
      {"tenant.x_content_type_options", {"--tenant-x-content-type-options", "AONBHARR_TENANT_X_CONTENT_TYPE_OPTIONS"}},
      {"tenant.cross_origin_resource_policy", {"--tenant-cross-origin-resource-policy", "AONBHARR_TENANT_CROSS_ORIGIN_RESOURCE_POLICY"}},
      {"cluster.state", {"--cluster-state", "AONBHARR_CLUSTER_STATE"}},
  };
  for (const auto& [key, names] : expected) {
    const auto* setting = declared(reader, key);
    ASSERT_NE(setting, nullptr) << key;
    EXPECT_EQ(setting->flag, names.first) << key;
    EXPECT_EQ(setting->variable, names.second) << key;
  }
  EXPECT_EQ(reader.config_variable, "AONBHARR_CONFIG");
  EXPECT_EQ(reader.default_path, "/etc/aonbharr/config.yaml");
}

TEST(NodeSettings, VariablesComeFromTheEnvironmentGiven) {
  const FakeEnvironment environment({{"AONBHARR_HTTPS_LISTEN_PORT", "8443"}});
  EXPECT_EQ(node_settings(read({}, environment)).https.port, 8443);
  // A flag wins over a variable.
  EXPECT_EQ(node_settings(read({"--https-listen-port", "9443"}, environment)).https.port, 9443);
}

TEST(NodeSettings, TheHttpsListenerIsPort443UnlessGiven) {
  const auto settings = node_settings(read({}));
  EXPECT_EQ(settings.https.port, https_default_port);
  EXPECT_EQ(https_default_port, 443);
  EXPECT_FALSE(settings.https.tls);
  EXPECT_THROW((void)node_settings(read({"--https-listen-port", "65536"})), config::ConfigError);
  // A certificate without its key is refused.
  EXPECT_THROW((void)node_settings(read({"--https-tls-certificate", "/etc/aonbharr/cert.pem"})), config::ConfigError);
}

TEST(NodeSettings, TheOperationsListenerIsItsOwnOnLoopbackUnlessGiven) {
  EXPECT_EQ(node_settings(read({})).operations.port, 8443);
  EXPECT_EQ(node_settings(read({})).operations.address, "127.0.0.1");
  const auto settings = node_settings(read({"--operations-listen-port", "9443", "--operations-listen-address", "10.0.0.1"}));
  EXPECT_EQ(settings.operations.port, 9443);
  EXPECT_EQ(settings.operations.address, "10.0.0.1");
  EXPECT_EQ(settings.https.port, https_default_port);
  EXPECT_TRUE(settings.https.address.empty());
}

constexpr uint64_t extent = uint64_t{16} << 20;

TEST(NodeSettings, TheSpoolIsBoundedUnderTheNodesStateUnlessGiven) {
  const auto unset = spool_options(read({}), a_node(), extent);
  EXPECT_EQ(unset.directory, std::filesystem::path("/var/lib/aonbharr/spool"));
  EXPECT_EQ(unset.max_bytes, uint64_t{1} << 30);
  EXPECT_EQ(unset.principal_max_bytes, uint64_t{256} << 20);

  const auto given = spool_options(read({"--spool-path", "/srv/spool", "--spool-limit", "100000000", "--spool-principal-limit", "50000000"}), a_node(), extent);
  EXPECT_EQ(given.directory, std::filesystem::path("/srv/spool"));
  EXPECT_EQ(given.max_bytes, 100000000u);
  EXPECT_EQ(given.principal_max_bytes, 50000000u);
  // Without its own, a principal's bound is never more than the whole.
  EXPECT_EQ(spool_options(read({"--spool-limit", "100000000"}), a_node(), extent).principal_max_bytes, 100000000u);
}

TEST(NodeSettings, ASpoolBoundThatCannotBeUsedIsRefused) {
  // Past the whole, and under one upload of an extent, which would then never be admitted.
  EXPECT_THROW((void)spool_options(read({"--spool-limit", "100000000", "--spool-principal-limit", "100000001"}), a_node(), extent), config::ConfigError);
  EXPECT_THROW((void)spool_options(read({"--spool-limit", "16777215"}), a_node(), extent), config::ConfigError);
  EXPECT_THROW((void)spool_options(read({"--spool-principal-limit", "16777215"}), a_node(), extent), config::ConfigError);
  EXPECT_NO_THROW((void)spool_options(read({"--spool-limit", "16777216"}), a_node(), extent));
}

// The tenants' set is bounded by its bytes, an operator's setting; the least holds one whole record.
TEST(NodeSettings, TheTenantsAreBoundedByTheirBytes) {
  EXPECT_EQ(tenant_loader_options(read({})).tenants_bytes, uint64_t{256} << 20);
  EXPECT_EQ(tenant_loader_options(read({"--tenants-bytes", "1000000"})).tenants_bytes, 1000000u);
  EXPECT_THROW((void)tenant_loader_options(read({"--tenants-bytes", std::to_string(names::tenant_max_bytes - 1)})), config::ConfigError);
  EXPECT_NO_THROW((void)tenant_loader_options(read({"--tenants-bytes", std::to_string(names::tenant_max_bytes)})));
}

// nginx's large_client_header_buffers: one line in 8 KiB by default, the operator's to set. A path is
// read with it and Dagda keys the path, so it is never past Dagda's tree key bound, which the refusal
// names; nor is it nothing.
TEST(NodeSettings, TheHeaderLineIsTheOperatorsUpToWhatDagdaKeys) {
  EXPECT_EQ(header_line_bytes(read({})), 8192u);
  EXPECT_EQ(header_line_bytes(read({"--http-header-line-bytes", "4096"})), 4096u);
  EXPECT_EQ(header_line_bytes(read({"--http-header-line-bytes", std::to_string(names::path_max_bytes)})), names::path_max_bytes);
  EXPECT_THROW((void)header_line_bytes(read({"--http-header-line-bytes", "0"})), config::ConfigError);
  try {
    (void)header_line_bytes(read({"--http-header-line-bytes", std::to_string(names::path_max_bytes + 1)}));
    ADD_FAILURE() << "a line past what Dagda keys is taken";
  } catch (const config::ConfigError& error) {
    EXPECT_NE(std::string(error.what()).find("http.header_line_bytes"), std::string::npos) << error.what();
    EXPECT_NE(std::string(error.what()).find("Dagda"), std::string::npos) << error.what();
  }
}

// nginx's large_client_header_buffers again: a head of at least 4 lines of 8 KiB, 32 KiB, by default,
// which is Dannan's own, and the operator's to set. A head that cannot hold one whole line would refuse
// what the line takes, so it is never under it, and the refusal names both.
TEST(NodeSettings, TheRequestHeadIsTheOperatorsAndHoldsAWholeLine) {
  EXPECT_EQ(node_settings(read({})).header_bytes, dannan::http::ServerOptions{}.header_bytes);
  EXPECT_GE(node_settings(read({})).header_bytes, 32u * 1024);
  EXPECT_EQ(node_settings(read({"--http-header-bytes", "131072"})).header_bytes, 131072u);
  EXPECT_EQ(node_settings(read({"--http-header-line-bytes", "4096", "--http-header-bytes", "4096"})).header_bytes, 4096u);
  try {
    (void)node_settings(read({"--http-header-bytes", "8191"}));
    ADD_FAILURE() << "a head under one line is taken";
  } catch (const config::ConfigError& error) {
    EXPECT_NE(std::string(error.what()).find("http.header_bytes"), std::string::npos) << error.what();
    EXPECT_NE(std::string(error.what()).find("http.header_line_bytes"), std::string::npos) << error.what();
  }
}

// Uploads whose objects are in memory at once while written (law 4); the rest wait on disk, in order,
// so the bound refuses nothing. At least one, or no upload would ever be written.
TEST(NodeSettings, TheUploadsWrittenAtOnceAreTheOperators) {
  EXPECT_EQ(node_settings(read({})).writing_max, serve::UploadsOptions{}.writing_max);
  EXPECT_EQ(node_settings(read({"--uploads-writing-max", "16"})).writing_max, 16u);
  EXPECT_THROW((void)node_settings(read({"--uploads-writing-max", "0"})), config::ConfigError);
}

// A listing's page is cut to the operator's most, and a page smaller than the default is the default;
// the entries one page visits are bounded so that a page of skipped paths still ends (law 4). Each at
// least one, or no page would hold anything.
TEST(NodeSettings, TheAdminListingsBoundsAreTheOperators) {
  const auto unset = node_settings(read({}));
  EXPECT_EQ(unset.admin.bounds.limit_max, serve::ListingBounds{}.limit_max);
  EXPECT_EQ(unset.admin.bounds.limit_default, serve::ListingBounds{}.limit_default);
  EXPECT_EQ(unset.admin.listing_visits, serve::AdminOptions{}.listing_visits);
  const auto given = node_settings(read({"--admin-page-max", "5000", "--admin-listing-visits", "7"}));
  EXPECT_EQ(given.admin.bounds.limit_max, 5000u);
  EXPECT_EQ(given.admin.bounds.limit_default, serve::ListingBounds{}.limit_default);
  EXPECT_EQ(given.admin.listing_visits, 7u);
  const auto small = node_settings(read({"--admin-page-max", "10"}));
  EXPECT_EQ(small.admin.bounds.limit_max, 10u);
  EXPECT_EQ(small.admin.bounds.limit_default, 10u);
  EXPECT_THROW((void)node_settings(read({"--admin-page-max", "0"})), config::ConfigError);
  EXPECT_THROW((void)node_settings(read({"--admin-listing-visits", "0"})), config::ConfigError);
}

// A tenant write's body is bounded (law 4), at 1 MiB unless the operator says; its deadline is
// whole seconds, 30 unless the operator says. Neither may be zero, or no write could be made.
TEST(NodeSettings, TheAdminWritesBoundsAreTheOperators) {
  const auto unset = node_settings(read({}));
  EXPECT_EQ(unset.admin.body_bytes, uint64_t{1} << 20);
  EXPECT_EQ(unset.write_deadline, std::chrono::seconds(30));
  const auto given = node_settings(read({"--admin-body-bytes", "4096", "--admin-write-deadline", "90"}));
  EXPECT_EQ(given.admin.body_bytes, 4096u);
  EXPECT_EQ(given.write_deadline, std::chrono::seconds(90));
  // The route waits past the write's own deadline, so that the write's answer is the one given.
  EXPECT_GT(unset.admin.write_wait, unset.write_deadline);
  EXPECT_GT(given.admin.write_wait, given.write_deadline);
  EXPECT_THROW((void)node_settings(read({"--admin-body-bytes", "0"})), config::ConfigError);
  EXPECT_THROW((void)node_settings(read({"--admin-write-deadline", "0"})), config::ConfigError);
  EXPECT_THROW((void)node_settings(read({"--admin-write-deadline", "30s"})), config::ConfigError);
}

// An admin request's own time, and what its body and answer take on the wire past it: the kit's settings,
// under its names and in its unit, at its defaults unless the operator says. A slow client is the
// operator's to allow for. Neither may be zero, or nothing would be answered, nor too long to be a time.
TEST(NodeSettings, TheAdminRequestsTimesAreTheOperators) {
  const auto unset = node_settings(read({}));
  EXPECT_EQ(unset.admin_deadline, dannan::admin::ApiOptions{}.deadline);
  EXPECT_EQ(unset.admin_transfer, dannan::admin::ApiOptions{}.transfer);
  const auto given = node_settings(read({"--admin-deadline-ms", "1500", "--admin-transfer-ms", "600000"}));
  EXPECT_EQ(given.admin_deadline, std::chrono::milliseconds(1500));
  EXPECT_EQ(given.admin_transfer, std::chrono::minutes(10));
  // A write's route has a time of its own.
  EXPECT_EQ(given.admin.write_wait, unset.admin.write_wait);
  for (const std::string flag : {"--admin-deadline-ms", "--admin-transfer-ms"})
    for (const std::string value : {"0", "-1", "30s", "9223372036854775807"})
      EXPECT_THROW((void)node_settings(read({flag, value})), config::ConfigError) << flag << " " << value;
}

// Nothing of the console, no origin and no token unless the operator says. The tokens are the file's
// alone: a flag or a variable would show a program's credential to whoever lists processes.
TEST(NodeSettings, TheConsoleItsOriginsAndTheTokensAreTheOperators) {
  const auto unset = node_settings(read({}));
  EXPECT_TRUE(unset.admin_origins.empty());
  EXPECT_FALSE(unset.admin_web);
  const auto given = node_settings(read({"--admin-origins", "https://a.example", "--admin-origins", "https://b.example", "--admin-web", "/usr/share/web"}));
  EXPECT_EQ(given.admin_origins, (std::vector<std::string>{"https://a.example", "https://b.example"}));
  EXPECT_EQ(given.admin_web, std::filesystem::path("/usr/share/web"));
  EXPECT_THROW((void)node_settings(read({"--admin-web", ""})), config::ConfigError);

  const FakeEnvironment none({});
  const auto reader = program_reader(none);
  const auto* tokens = declared(reader, "admin.tokens");
  ASSERT_NE(tokens, nullptr);
  EXPECT_TRUE(tokens->flag.empty());
  EXPECT_TRUE(tokens->variable.empty());
}

// No issuer is trusted unless the operator says. Each is an https origin (OpenID Connect Discovery 1.0,
// 3: no query or fragment), kept as written, since a token's `iss` is matched to it exactly. Roots
// without an issuer would do nothing, and are refused rather than taken for a check.
TEST(NodeSettings, TheIssuersOfAdminTokensAreTheOperators) {
  const auto unset = node_settings(read({}));
  EXPECT_TRUE(unset.admin_issuers.empty());
  EXPECT_FALSE(unset.admin_issuer_ca);
  const auto given = node_settings(
      read({"--admin-issuers", "https://lugh.example:18443", "--admin-issuers", "https://[2001:db8::1]", "--admin-issuer-ca", "/etc/aonbharr/roots.pem"}));
  EXPECT_EQ(given.admin_issuers, (std::vector<std::string>{"https://lugh.example:18443", "https://[2001:db8::1]"}));
  EXPECT_EQ(given.admin_issuer_ca, std::filesystem::path("/etc/aonbharr/roots.pem"));
  for (const std::string bad : {"http://lugh.example", "lugh.example", "https://", "https:///realm", "https://:443", "https://lugh.example?a",
                                "https://lugh.example#a", "https://lugh.example /", "https://lugh.example\n"}) {
    try {
      (void)node_settings(read({"--admin-issuers", bad}));
      ADD_FAILURE() << "taken: " << bad;
    } catch (const config::ConfigError& error) {
      EXPECT_NE(std::string(error.what()).find("admin.issuers"), std::string::npos) << error.what();
    }
  }
  EXPECT_THROW((void)node_settings(read({"--admin-issuer-ca", "/etc/aonbharr/roots.pem"})), config::ConfigError);
}

// The two relaxations a call to an issuer may use are the operator's to refuse, apart (P0).
TEST(NodeSettings, TheIssuersRelaxationsAreNamedAndRefusedApart) {
  const auto unset = node_settings(read({}));
  EXPECT_EQ(unset.issuer_groups.name, "issuer.groups");
  EXPECT_EQ(unset.issuer_peer.name, "issuer.peer");
  EXPECT_FALSE(unset.issuer_groups.refuse);
  EXPECT_FALSE(unset.issuer_peer.refuse);
  const auto groups = node_settings(read({"--tls-relaxations-issuer-groups-refuse", "yes"}));
  EXPECT_TRUE(groups.issuer_groups.refuse);
  EXPECT_FALSE(groups.issuer_peer.refuse);
  const auto peer = node_settings(read({"--tls-relaxations-issuer-peer-refuse", "yes"}));
  EXPECT_FALSE(peer.issuer_groups.refuse);
  EXPECT_TRUE(peer.issuer_peer.refuse);
}

// The tenant's Cache-Control is read as the field is, within the operator's line.
TEST(NodeSettings, ATenantsCacheIsReadWithinTheHeaderLine) {
  const std::string cache = "max-age=1," + std::string(200, ' ');
  EXPECT_NO_THROW((void)tenant_change(read({"--tenant-id", "acme", "--tenant-cache", cache})));
  EXPECT_THROW((void)tenant_change(read({"--tenant-id", "acme", "--http-header-line-bytes", "100", "--tenant-cache", cache})), config::ConfigError);
}

TEST(NodeSettings, TheStoresDataDirectoryIsRequired) {
  EXPECT_THROW((void)store_options(read(with({})), a_node()), config::ConfigError);
  EXPECT_THROW((void)store_options(read(with({"--storage-data-path", "/srv/data"})), a_node()), config::ConfigError);
  EXPECT_THROW((void)store_options(read(with({"--storage-data-path", "/srv/data", "--storage-data-limit", "0"})), a_node()), config::ConfigError);
  const auto options =
      store_options(read(with({"--storage-data-path", "/srv/data", "--storage-data-limit", "1000000", "--storage-data-reserve-free", "4096"})), a_node());
  ASSERT_EQ(options.pool.backends.size(), 1u);
  EXPECT_EQ(options.pool.backends[0].path, std::filesystem::path("/srv/data"));
  EXPECT_EQ(options.pool.backends[0].limit, 1000000u);
  EXPECT_EQ(options.pool.backends[0].reserve_free, 4096u);
}

// The copies kept of each file: Dagda's own number unless the operator says, with no most of ours, as Dagda
// keeps no more than there are members. None is no store.
TEST(NodeSettings, TheCopiesKeptOfEachFileAreTheOperators) {
  const auto asked = [](std::vector<std::string> more) {
    more.insert(more.end(), {"--storage-data-path", "/srv/data", "--storage-data-limit", "1000000"});
    return store_options(read(with(more)), a_node()).store.replication;
  };
  EXPECT_EQ(asked({}), dagda::store::DistributedStoreOptions{}.replication);
  EXPECT_EQ(asked({"--storage-data-replicas", "1"}), 1u);
  EXPECT_EQ(asked({"--storage-data-replicas", "4"}), 4u);
  EXPECT_EQ(asked({"--storage-data-replicas", "100000"}), 100000u);
  EXPECT_THROW((void)asked({"--storage-data-replicas", "0"}), config::ConfigError);
  EXPECT_THROW((void)asked({"--storage-data-replicas", "all"}), config::ConfigError);
}

TEST(NodeSettings, TheStoreIsTheStacksUnderTheNodesState) {
  const auto options = store_options(read(with({"--storage-data-path", "/srv/data", "--storage-data-limit", "1000000"})), a_node());
  EXPECT_EQ(options.state, std::filesystem::path("/var/lib/aonbharr/dagda"));
  EXPECT_TRUE(options.heads);
}

// Domain v1's key, as Macha's node and Dagda's root make it (dagda/domain/storage_key.h):
// HKDF-SHA256 over the SHA-256 of the cluster key file, its trailing CR and LF removed, no salt,
// "macha/storage/v1", 32 bytes. Another derivation would leave the store's data sealed shut.
TEST(NodeSettings, TheStoresKeyIsDomainOnesFromTheClusterKeyFile) {
  const dannan::crypto::openssl::EvpHash sha256(dannan::crypto::algorithm::sha256);
  const auto hkdf = std::make_shared<const dannan::crypto::openssl::EvpHkdf>(dannan::crypto::algorithm::sha256);
  dannan::test::sim::Random random(5);
  dannan::test::sim::Disk disk(random);
  const std::string secret(64, 'k');
  dannan::identity::durable_create_file("/keys/cluster.key", secret + "\r\n", disk);

  const auto key = store_key(read({"--cluster-key", "/keys/cluster.key"}), disk, sha256, hkdf);
  ASSERT_TRUE(key);
  const auto master = sha256.digest(std::span(reinterpret_cast<const uint8_t*>(secret.data()), secret.size()));
  const std::string_view label = "macha/storage/v1";
  const auto expected = hkdf->derive(master, {}, std::span(reinterpret_cast<const uint8_t*>(label.data()), label.size()), 32);
  EXPECT_TRUE(std::equal(key->bytes().begin(), key->bytes().end(), expected.reveal().begin(), expected.reveal().end()));
}

TEST(NodeSettings, AClusterKeyFileThatCannotBeReadIsRefusedByItsSetting) {
  const dannan::crypto::openssl::EvpHash sha256(dannan::crypto::algorithm::sha256);
  const auto hkdf = std::make_shared<const dannan::crypto::openssl::EvpHkdf>(dannan::crypto::algorithm::sha256);
  dannan::test::sim::Random random(5);
  dannan::test::sim::Disk disk(random);
  try {
    (void)store_key(read({"--cluster-key", "/keys/missing.key"}), disk, sha256, hkdf);
    FAIL() << "a key file not there was taken";
  } catch (const config::ConfigError& error) {
    EXPECT_NE(std::string(error.what()).find("cluster.key"), std::string::npos) << error.what();
  }
  EXPECT_THROW((void)store_key(read({}), disk, sha256, hkdf), config::ConfigError);
}

TEST(NodeSettings, ANodeNeedsItsStateAndTheClusterKey) {
  EXPECT_THROW(require_node(read({}), a_node()), config::ConfigError);
  EXPECT_THROW(require_node(read(keyed), dannan::NodeConfig{}), config::ConfigError);
  EXPECT_NO_THROW(require_node(read(keyed), a_node()));
}

// The store's ledgers are kept under a key of the node's own, which only its custody gives.
TEST(NodeSettings, ANodeWithoutKeyCustodyIsRefusedByName) {
  auto node = a_node();
  node.custody.reset();
  try {
    require_node(read(keyed), node);
    FAIL() << "a node without custody was taken";
  } catch (const config::ConfigError& refused) {
    EXPECT_NE(std::string(refused.what()).find("cluster.custody.passphrase_env"), std::string::npos) << refused.what();
    EXPECT_NE(std::string(refused.what()).find("cluster.custody.credential"), std::string::npos) << refused.what();
  }
}

const std::vector<std::string> a_tenant{"--tenant-id",    "acme",     "--tenant-hosts",       "www.acme.org", "--tenant-hosts",      "acme.org",
                                        "--tenant-hosts", "acme.org", "--tenant-entries-max", "1000",         "--tenant-upload-max", "1048576"};

// `a_tenant` with each of `flag`'s values left out, or given as `value`.
std::vector<std::string> a_tenant_but(const std::string& flag, const std::optional<std::string>& value) {
  std::vector<std::string> out;
  for (size_t i = 0; i + 1 < a_tenant.size(); i += 2)
    if (a_tenant[i] != flag) out.insert(out.end(), {a_tenant[i], a_tenant[i + 1]});
  if (value) out.insert(out.end(), {flag, *value});
  return out;
}

TEST(NodeSettings, ANewTenantIsItsIdHostsAndBounds) {
  const auto asked = new_tenant(read(a_tenant));
  EXPECT_EQ(asked.id, "acme");
  EXPECT_EQ(asked.key_id, "first");
  // In the record's order, each once, however they were given.
  EXPECT_EQ(asked.tenant.hosts, (std::vector<std::string>{"acme.org", "www.acme.org"}));
  EXPECT_EQ(asked.tenant.entries_max, 1000u);
  EXPECT_EQ(asked.tenant.upload_max, 1048576u);
  EXPECT_EQ(new_tenant(read(a_tenant_but("--tenant-key", "ci"))).key_id, "ci");
}

TEST(NodeSettings, ANewTenantMissingOrOutsideTheGrammarIsRefusedByKey) {
  struct Case {
    const char* flag;
    const char* key;
    std::optional<std::string> value;
  };
  const std::vector<Case> cases{
      {"--tenant-id", "tenant.id", std::nullopt},
      {"--tenant-id", "tenant.id", "../acme"},
      {"--tenant-hosts", "tenant.hosts", std::nullopt},
      {"--tenant-hosts", "tenant.hosts", "ACME.org"},
      {"--tenant-entries-max", "tenant.entries_max", std::nullopt},
      {"--tenant-entries-max", "tenant.entries_max", "0"},
      {"--tenant-upload-max", "tenant.upload_max", std::nullopt},
      {"--tenant-upload-max", "tenant.upload_max", "0"},
      {"--tenant-key", "tenant.key", "First Key"},
  };
  for (const auto& one : cases) {
    try {
      (void)new_tenant(read(a_tenant_but(one.flag, one.value)));
      ADD_FAILURE() << one.key << " taken: " << one.value.value_or("(none)");
    } catch (const config::ConfigError& error) {
      EXPECT_NE(std::string(error.what()).find(one.key), std::string::npos) << error.what();
    }
  }
}

std::vector<std::string> a_tenant_and(const std::vector<std::string>& more) {
  auto out = a_tenant;
  out.insert(out.end(), more.begin(), more.end());
  return out;
}

TEST(NodeSettings, ANewTenantMayBeGivenWhatAPageNeeds) {
  EXPECT_EQ(new_tenant(read(a_tenant)).tenant.fallback, "");
  const auto asked = new_tenant(read(a_tenant_and({"--tenant-fallback", "/index.html", "--tenant-fallback-except", "/assets/", "--tenant-fallback-except",
                                                   "/.well-known/", "--tenant-cache", "no-cache", "--tenant-referrer-policy", "no-referrer",
                                                   "--tenant-content-security-policy", "default-src 'self'"})))
                         .tenant;
  EXPECT_EQ(asked.fallback, "/index.html");
  EXPECT_EQ(asked.fallback_except, (std::vector<std::string>{"/.well-known/", "/assets/"}));
  EXPECT_EQ(asked.cache, names::CachePolicy{.no_cache = true});
  EXPECT_EQ(asked.headers, (std::vector<names::TenantHeader>{{"content-security-policy", "default-src 'self'"}, {"referrer-policy", "no-referrer"}}));
  EXPECT_THROW((void)new_tenant(read(a_tenant_and({"--tenant-fallback-except", "/assets/"}))), config::ConfigError);
}

TEST(NodeSettings, AChangeIsWhatIsNamedAndNothingElse) {
  const auto asked = tenant_change(read({"--tenant-id", "acme", "--tenant-content-security-policy", "default-src 'self'"}));
  EXPECT_EQ(asked.id, "acme");
  names::TenantChange expected;
  expected.headers = {{"content-security-policy", "default-src 'self'"}};
  EXPECT_EQ(asked.change, expected);
}

// "`set-tenant` may now take hosts, bounds and the index": hosts are given whole, in the record's
// order, each once, in place of those held; an empty index clears it.
TEST(NodeSettings, AChangeMayGiveHostsBoundsAndTheIndex) {
  const auto asked = tenant_change(read({"--tenant-id", "acme", "--tenant-hosts", "www.acme.org", "--tenant-hosts", "acme.org", "--tenant-hosts", "acme.org",
                                         "--tenant-entries-max", "7", "--tenant-upload-max", "9", "--tenant-index", "index.html"}));
  names::TenantChange expected;
  expected.hosts = {"acme.org", "www.acme.org"};
  expected.entries_max = 7;
  expected.upload_max = 9;
  expected.index = "index.html";
  EXPECT_EQ(asked.change, expected);

  names::TenantChange cleared;
  cleared.index = "";
  EXPECT_EQ(tenant_change(read({"--tenant-id", "acme", "--tenant-index", ""})).change, cleared);
  names::TenantChange one;
  one.upload_max = 9;
  EXPECT_EQ(tenant_change(read({"--tenant-id", "acme"}, FakeEnvironment({{"AONBHARR_TENANT_UPLOAD_MAX", "9"}}))).change, one) << "the rest is left alone";
}

// "The tenant record": the index name is index.html by default, and empty turns the index rule off.
TEST(NodeSettings, ANewTenantMayBeGivenAnIndex) {
  EXPECT_EQ(new_tenant(read(a_tenant)).tenant.index, "index.html");
  EXPECT_EQ(new_tenant(read(a_tenant_and({"--tenant-index", "home.html"}))).tenant.index, "home.html");
  EXPECT_EQ(new_tenant(read(a_tenant_and({"--tenant-index", ""}))).tenant.index, "");
  EXPECT_THROW((void)new_tenant(read(a_tenant_and({"--tenant-index", "a/b"}))), config::ConfigError);
}

// "Response headers by name": tenant.headers, a list of `Name: value`, each from a repeated flag
// whole, a name in any case kept in lower case, sorted beside the ten's own settings.
TEST(NodeSettings, ATenantMayBeGivenHeadersByName) {
  const auto asked = new_tenant(read(a_tenant_and({"--tenant-headers", "X-Robots-Tag: noindex, nofollow", "--tenant-headers", "Link:</a.css>; rel=preload",
                                                   "--tenant-referrer-policy", "no-referrer"})))
                         .tenant;
  EXPECT_EQ(asked.headers,
            (std::vector<names::TenantHeader>{{"link", "</a.css>; rel=preload"}, {"referrer-policy", "no-referrer"}, {"x-robots-tag", "noindex, nofollow"}}));
  const auto change = tenant_change(read({"--tenant-id", "acme", "--tenant-headers", "x-robots-tag:", "--tenant-headers", "NEL: {}"}));
  names::TenantChange expected;
  expected.headers = {{"nel", "{}"}, {"x-robots-tag", ""}};
  EXPECT_EQ(change.change, expected) << "a name alone takes the header away";
}

// A list split on commas would cut a value in two: tenant.headers is no variable.
TEST(NodeSettings, HeadersByNameAreNoVariable) {
  EXPECT_THROW((void)tenant_change(read({"--tenant-id", "acme"}, FakeEnvironment({{"AONBHARR_TENANT_HEADERS", "x-robots-tag: noindex"}}))), config::ConfigError)
      << "a change of nothing";
}

// "An empty value clears it": told from a setting not given, whichever layer gives it.
TEST(NodeSettings, AnEmptyValueIsAChangeThatClears) {
  names::TenantChange expected;
  expected.fallback = "";
  expected.fallback_except.emplace();
  expected.cache = names::CachePolicy{};
  expected.headers = {{"referrer-policy", ""}};
  EXPECT_EQ(tenant_change(
                read({"--tenant-id", "acme", "--tenant-fallback", "", "--tenant-fallback-except", "", "--tenant-cache", "", "--tenant-referrer-policy", ""}))
                .change,
            expected);
  names::TenantChange one;
  one.headers = {{"referrer-policy", ""}};
  EXPECT_EQ(tenant_change(read({"--tenant-id", "acme", "--tenant-referrer-policy="})).change, one);
  EXPECT_EQ(tenant_change(read({"--tenant-id", "acme"}, FakeEnvironment({{"AONBHARR_TENANT_REFERRER_POLICY", ""}}))).change, one);
}

// Spec 5.2: `replicated` unless the tenant asks for more or for less, which it may at any time.
TEST(NodeSettings, ATenantIsReplicatedUnlessItAsksForAnotherLevel) {
  const std::vector<std::string> least{"--tenant-id", "acme", "--tenant-hosts", "acme.org", "--tenant-entries-max", "5", "--tenant-upload-max", "5"};
  EXPECT_EQ(new_tenant(read(least)).tenant.durability, names::Durability::replicated);
  auto more = least;
  more.insert(more.end(), {"--tenant-durability", "durable"});
  EXPECT_EQ(new_tenant(read(more)).tenant.durability, names::Durability::durable);
  names::TenantChange one;
  one.durability = names::Durability::durable;
  EXPECT_EQ(tenant_change(read({"--tenant-id", "acme", "--tenant-durability", "durable"})).change, one);
  one.durability = names::Durability::replicated;
  EXPECT_EQ(tenant_change(read({"--tenant-id", "acme", "--tenant-durability", "replicated"})).change, one);
  one.durability = names::Durability::persisted;
  EXPECT_EQ(tenant_change(read({"--tenant-id", "acme", "--tenant-durability", "persisted"})).change, one);
}

TEST(NodeSettings, AChangeThatCannotBeUsedIsRefusedByKey) {
  const std::vector<std::pair<std::string, std::vector<std::string>>> cases{
      {"nothing", {}},
      {"tenant.hosts", {"--tenant-hosts", "ACME.org"}},
      {"tenant.hosts", {"--tenant-hosts", ""}},
      {"tenant.entries_max", {"--tenant-entries-max", "0"}},
      {"tenant.entries_max", {"--tenant-entries-max", ""}},
      {"tenant.upload_max", {"--tenant-upload-max", "0"}},
      {"tenant.index", {"--tenant-index", "a/b"}},
      {"tenant.index", {"--tenant-index", ".."}},
      {"tenant.key", {"--tenant-key", "ci"}},
      {"tenant.fallback", {"--tenant-fallback", "index.html"}},
      {"tenant.fallback_except", {"--tenant-fallback-except", "assets"}},
      {"tenant.fallback_except", {"--tenant-fallback", "", "--tenant-fallback-except", "/assets/"}},
      {"tenant.cache", {"--tenant-cache", "public"}},
      {"tenant.durability", {"--tenant-durability", "local"}},
      {"tenant.durability", {"--tenant-durability", ""}},
      {"tenant.x_content_type_options", {"--tenant-x-content-type-options", "sniff"}},
      {"tenant.content_security_policy", {"--tenant-content-security-policy", std::string(names::tenant_max_bytes + 1, 'a')}},
      {"tenant.headers", {"--tenant-headers", "x-robots-tag"}},
      {"tenant.headers", {"--tenant-headers", ": a"}},
      {"tenant.headers", {"--tenant-headers", "x robots: a"}},
      {"tenant.headers", {"--tenant-headers", "Set-Cookie: a=b"}},
      {"tenant.headers", {"--tenant-headers", "x-a: a\tb"}},
      {"tenant.headers", {"--tenant-headers", "x-a: a", "--tenant-headers", "X-A: b"}},
      {"tenant.headers", {"--tenant-headers", "Referrer-Policy: no-referrer", "--tenant-referrer-policy", "no-referrer"}},
  };
  for (const auto& [key, more] : cases) {
    std::vector<std::string> arguments{"--tenant-id", "acme"};
    arguments.insert(arguments.end(), more.begin(), more.end());
    try {
      (void)tenant_change(read(arguments));
      ADD_FAILURE() << key << " taken";
    } catch (const config::ConfigError& error) {
      EXPECT_NE(std::string(error.what()).find(key), std::string::npos) << error.what();
    }
  }
  EXPECT_THROW((void)tenant_change(read({"--tenant-fallback", "/index.html"})), config::ConfigError);
  EXPECT_THROW((void)tenant_change(read({"--tenant-id", "../acme", "--tenant-fallback", "/index.html"})), config::ConfigError);
}

// stand-down names one member by its node id, and nothing else.
TEST(NodeSettings, AStandDownNamesOneMember) {
  dannan::identity::NodeId member;
  member.bytes[15] = 3;
  const auto text = dannan::identity::to_string(member);
  EXPECT_EQ(stand_down_member(read({"--stand-down-member", text})), member);
  EXPECT_THROW((void)stand_down_member(read({})), config::ConfigError);
  EXPECT_THROW((void)stand_down_member(read({"--stand-down-member", "../" + text})), config::ConfigError);
  EXPECT_THROW((void)stand_down_member(read({"--stand-down-member", "not a node"})), config::ConfigError);
}

}  // namespace
}  // namespace aonbharr::node
