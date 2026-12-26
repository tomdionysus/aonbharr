//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// aonbharrd: one member of Aonbharr, a Dannan node with its Dagda store. Every member is the same;
// no member is special. Its main is Dannan's node-program helper: the settings (cluster.*, log.*,
// node.* and Aonbharr's own, aonbharr/node/settings.h; `aonbharrd --help` lists them), the node,
// signals and the drain. This is the composition root: every component is made here and given its
// collaborators, and each is stopped here, in reverse order of its making.
//
// The node joins its cluster, opens its store, loads the tenants (`aonbharr.tenants`), follows their
// paths (`aonbharr.paths`) and empties the directory uploads wait in (`aonbharr.uploads`), and says how
// each stands on the node's Status (aonbharr/node/status.h). It then listens twice (`aonbharr.serve`;
// aonbharr/node/listeners.h): the HTTPS listener serves the tenants' files and takes their uploads, and
// the operations listener is Dannan's admin kit (aonbharr/node/admin.h): /health, /ready, /api/v1/ and
// the console's module. Its callers are the configured tokens and, where admin.issuers names any, the
// bearers of Lugh's (aonbharr/node/issuers.h). A reload reads both certificates and the admin tokens again. It refuses to
// start when a linked library is not the version its headers say (aonbharr/node/versions.h).
//
// `aonbharrd add-tenant` leaves a new tenant for the daemon to write, and prints its upload key once
// (aonbharr/serve/new_tenant.h). The daemon takes up what is left when it starts and when it is told
// to reload (aonbharr/names/tenant_intake.h). `aonbharrd set-tenant` leaves a change to a tenant in
// the same way. `aonbharrd stand-down` leaves the operator's word that a dead member has gone, which
// the daemon takes up when it starts and when it is reloaded (aonbharr/node/stand_down.h).

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/namespace.h"
#include "aonbharr/names/paths_health.h"
#include "aonbharr/names/tenant_intake.h"
#include "aonbharr/names/tenant_loader.h"
#include "aonbharr/names/tenant_witness.h"
#include "aonbharr/node/admin.h"
#include "aonbharr/node/issuers.h"
#include "aonbharr/node/listeners.h"
#include "aonbharr/node/settings.h"
#include "aonbharr/node/stand_down.h"
#include "aonbharr/node/status.h"
#include "aonbharr/node/versions.h"
#include "aonbharr/serve/admin_api.h"
#include "aonbharr/serve/drain.h"
#include "aonbharr/serve/files.h"
#include "aonbharr/serve/new_tenant.h"
#include "aonbharr/serve/spool.h"
#include "aonbharr/serve/spool_opener.h"
#include "aonbharr/serve/upload_key.h"
#include "aonbharr/serve/uploads.h"
#include "aonbharr/version.h"
#include "dagda/context.h"
#include "dagda/domain/wrap.h"
#include "dagda/node.h"
#include "dagda/store/local_store_files.h"
#include "dannan/admin/api.h"
#include "dannan/admin/common.h"
#include "dannan/admin/dannan_routes.h"
#include "dannan/admin/lists.h"
#include "dannan/admin/sign_on.h"
#include "dannan/admin/tokens.h"
#include "dannan/config/environment.h"
#include "dannan/contract/time_source.h"
#include "dannan/crypto/openssl/adapters.h"
#include "dannan/crypto/openssl/standard.h"
#include "dannan/http/server.h"
#include "dannan/http/static_site.h"
#include "dannan/identity/secure_memory.h"
#include "dannan/listen/certificates.h"
#include "dannan/listen/listener.h"
#include "dannan/sched/worker_pool.h"
#include "dannan/storage/file_system.h"
#include "dannan/supervise/node_program.h"
#include "lugh/client/admin_verifier.h"
#include "lugh/client/relying_party.h"

namespace {

constexpr const char* readiness_check = "aonbharr.serve";
constexpr const char* tenants_check = "aonbharr.tenants";
constexpr const char* paths_check = "aonbharr.paths";
constexpr const char* uploads_check = "aonbharr.uploads";
// The listeners' names are their settings' too.
constexpr const char* https_listener = "https";
constexpr const char* operations_listener = "operations";
// The admin kit's service, and so the audience of its tokens and what their scopes begin with.
constexpr const char* service = "aonbharr";

// Why this process may not leave a file in `state` for the daemon, empty when it may: the daemon
// runs as the directory's owner, and could not read a file of anyone else's.
std::string not_the_owner(const std::string& state) {
  struct stat found{};
  if (::stat(state.c_str(), &found) != 0) return "the state directory " + state + ": " + std::strerror(errno);
  if (found.st_uid == ::geteuid()) return {};
  return "the state directory " + state + " belongs to another user: run this as the daemon's, with runuser";
}

// Runs a command that leaves a file for the daemon, saying on stderr why it could not.
template <class Command>
int leaving(Command command) {
  try {
    return command();
  } catch (const dannan::config::ConfigError& error) {
    std::fprintf(stderr, "aonbharrd: %s\n", error.what());
    return 2;
  } catch (const std::exception& error) {
    std::fprintf(stderr, "aonbharrd: %s\n", error.what());
    return 1;
  }
}

// Where what waits for the daemon is left, `under` the state directory. Throws ConfigError without
// a state directory, and std::runtime_error when this process may not leave a file there.
dannan::storage::Path waiting_directory(const dannan::config::Settings& read, const char* under = aonbharr::names::waiting_tenants_directory) {
  const auto state = read.path_of("cluster.state");
  if (!state) throw dannan::config::ConfigError("cluster.state is required: the node's state directory");
  if (const auto why = not_the_owner(*state); !why.empty()) throw std::runtime_error(why);
  return dannan::storage::Path(*state) / under;
}

int add_tenant(const dannan::config::Settings& read, dannan::storage::FileSystem& disk) {
  using namespace aonbharr;
  return leaving([&read, &disk] {
    const auto asked = node::new_tenant(read);
    const auto waiting = waiting_directory(read);
    const auto token = serve::leave_new_tenant(asked, dannan::identity::Secret::random(serve::upload_secret_bytes), waiting, disk);
    // The key goes alone to stdout, so that it can be piped to where it is kept.
    std::fprintf(stderr, "the tenant %s waits for the daemon: reload it, or start it. Its upload key, shown only now:\n", asked.id.c_str());
    const auto text = token.reveal();
    if (std::fwrite(text.data(), 1, text.size(), stdout) != text.size() || std::fputc('\n', stdout) == EOF || std::fflush(stdout) != 0) {
      std::fprintf(stderr, "aonbharrd: the upload key could not be written out; remove %s before a new one is asked for\n", (waiting / asked.id).c_str());
      return 1;
    }
    return 0;
  });
}

int set_tenant(const dannan::config::Settings& read, dannan::storage::FileSystem& disk, const dannan::contract::WallClock& wall) {
  using namespace aonbharr;
  return leaving([&read, &disk, &wall] {
    auto asked = node::tenant_change(read);
    asked.change.left = static_cast<int64_t>(wall.unix_ms() / 1000);
    const auto left = serve::leave_tenant_change(asked.id, asked.change, waiting_directory(read), disk);
    std::fprintf(stderr,
                 "the change to the tenant %s is left for the daemon as %s: it is applied when the daemon is next reloaded or started and every member "
                 "answers, and the journal says what came of it; make one change at a time, on one member\n",
                 asked.id.c_str(), left.c_str());
    return 0;
  });
}

int stand_down(const dannan::config::Settings& read, dannan::storage::FileSystem& disk) {
  using namespace aonbharr;
  return leaving([&read, &disk] {
    const auto member = node::stand_down_member(read);
    const auto left = node::leave_stand_down(member, waiting_directory(read, node::waiting_stand_downs_directory), disk);
    std::fprintf(stderr,
                 "the word that %s has gone is left for the daemon as %s: it is taken up when the daemon is next reloaded or started, and the journal says "
                 "what came of it; give it on every live member, as each keeps its own roster\n",
                 dannan::identity::to_string(member).c_str(), left.c_str());
    return 0;
  });
}

// Takes up the members left to stand down on a worker, which waits on the disk and the state device.
void stand_down_left(dannan::Context& context, dannan::storage::FileSystem& disk, const dannan::storage::Path& directory,
                     const dannan::status::ScopedLogger& log) {
  const dannan::sched::WorkContext work(dannan::sched::FrameType::loader, context.time().source().now() + std::chrono::seconds(30), nullptr, "stand-down");
  const auto submitted = context.workers().submit(work, [&nodes = context.nodes(), &disk, directory, log](dannan::sched::WorkerPool::Turn&) {
    (void)aonbharr::node::take_up_stand_downs(directory, disk, [&nodes](const dannan::identity::NodeId& member) { return nodes.stand_down(member); }, log);
  });
  if (!submitted.accepted) log.error("the members left to stand down are not taken up: the workers took no more; reload to try again");
}

// Reads a listener's certificate again on a worker, which waits on the device. The task holds all it
// uses, so it may end after the program's stop has begun.
void read_again(dannan::Context& context, const std::string& name, std::shared_ptr<dannan::listen::Certificates> certificates,
                const dannan::status::ScopedLogger& log) {
  if (!certificates) return;
  const dannan::sched::WorkContext work(dannan::sched::FrameType::loader, context.time().source().now() + std::chrono::seconds(30), nullptr, "certificate");
  const auto submitted = context.workers().submit(work, [name, certificates = std::move(certificates), log](dannan::sched::WorkerPool::Turn&) {
    try {
      certificates->reload();
      log.info("the certificate of " + name + " was read again");
    } catch (const std::exception& error) {
      log.error("the certificate of " + name + " stays as it was: " + error.what());
    }
  });
  if (!submitted.accepted) log.error("the certificate of " + name + " stays as it was: the workers took no more");
}

// Reads the admin API's tokens again on a worker, which waits on the disk; those in force stay when
// they cannot be used. As read_again, the task holds the verifier.
void tokens_again(dannan::Context& context, std::shared_ptr<dannan::admin::TokenVerifier> tokens, const dannan::status::ScopedLogger& log) {
  if (!tokens) return;
  const dannan::sched::WorkContext work(dannan::sched::FrameType::loader, context.time().source().now() + std::chrono::seconds(30), nullptr, "admin-tokens");
  const auto submitted = context.workers().submit(work, [tokens = std::move(tokens), log](dannan::sched::WorkerPool::Turn&) {
    try {
      tokens->reload();
      log.info("the admin API's tokens were read again: " + std::to_string(tokens->size()));
    } catch (const std::exception& error) {
      log.error(std::string("the admin API's tokens stay as they were: ") + error.what());
    }
  });
  if (!submitted.accepted) log.error("the admin API's tokens stay as they were: the workers took no more");
}

}  // namespace

int main(int argc, char** argv) {
  using namespace aonbharr;

  try {
    node::require_linked(node::linked_libraries());
  } catch (const std::exception& error) {
    std::fprintf(stderr, "aonbharrd: %s\n", error.what());
    return 1;
  }

  // The process's ports: the program builds the node's own, and these are the rest of the root's.
  const dannan::crypto::openssl::StandardSuite crypto;
  const dannan::contract::SystemWallClock wall;
  dannan::storage::PosixFileSystem disk;
  // The admin tokens are read again at a reload as the start read them, from the same layers.
  const dannan::config::ProcessEnvironment environment;
  node::ConfiguredTokens configured_tokens(environment, {argv + 1, argv + argc});
  // The one hash the kit takes for them; the suite's is another.
  const dannan::crypto::openssl::EvpHash sha3_256(dannan::crypto::algorithm::sha3_256);
  dagda::store::PosixLocalStoreFiles store_files;
  // The store's wrap ports are the suite's; its key comes from the cluster key file loaded as
  // version 1, SHA-256 and HKDF-SHA256 (dagda/domain/storage_key.h), Dagda's bridge.
  const dagda::domain::WrapSuite wrap{crypto.suite().exchange, crypto.suite().kdf,      crypto.suite().frames,
                                      crypto.suite().entropy,  crypto.suite().verifier, crypto.suite().hash};
  const dannan::crypto::openssl::EvpHash sha256(dannan::crypto::algorithm::sha256);
  const auto hkdf_sha256 = std::make_shared<const dannan::crypto::openssl::EvpHkdf>(dannan::crypto::algorithm::sha256);

  dannan::supervise::ProgramSpec spec;
  spec.name = "aonbharrd";
  spec.prefix = std::string(node::settings_prefix);
  spec.version = aonbharr::version;
  spec.default_config = node::default_config;
  spec.settings = [](dannan::config::Reader& reader) { node::add_settings(reader); };
  spec.commands["add-tenant"] = [&disk](const dannan::config::Settings& read) { return add_tenant(read, disk); };
  spec.commands["set-tenant"] = [&disk, &wall](const dannan::config::Settings& read) { return set_tenant(read, disk, wall); };
  spec.commands["stand-down"] = [&disk](const dannan::config::Settings& read) { return stand_down(read, disk); };

  // Read and checked before any node is built, so a setting that cannot be used stops the start
  // (exit 2), naming it.
  node::NodeSettings settings;
  dagda::NodeOptions store_options;
  std::shared_ptr<const dagda::domain::StorageKey> store_key;
  serve::SpoolOptions spool_options;
  names::TenantLoaderOptions tenant_loader_options;
  dannan::storage::Path state_path;
  std::uint64_t extent_bytes = 0;
  dannan::identity::NodeId cluster_id;
  std::chrono::milliseconds clock_offset_bound{};
  std::optional<node::ConsoleModule> console;
  std::shared_ptr<dannan::listen::Certificates> files_certificates;
  std::shared_ptr<dannan::listen::Certificates> operations_certificates;
  spec.configure = [&](const dannan::config::Settings& read, dannan::NodeConfig& config) {
    node::require_node(read, config);
    settings = node::node_settings(read);
    state_path = config.state_path;
    cluster_id.bytes = config.key->cluster_id();  // require_node refused a node without one
    clock_offset_bound = config.clock_offset_bound;
    if (settings.admin_web) console = node::read_console_module(*settings.admin_web, disk);
    store_options = node::store_options(read, config);
    // The store's ports are the root's: dates on disk by the wall clock, durable writes through the
    // disk, and its pack and object files through the POSIX device.
    store_options.wall = &wall;
    store_options.files = &disk;
    store_options.store_files = &store_files;
    store_key = node::store_key(read, disk, sha256, hkdf_sha256);
    extent_bytes = store_options.store.extent_size;
    spool_options = node::spool_options(read, config, extent_bytes);
    tenant_loader_options = node::tenant_loader_options(read);
    // None for a listener that serves plain HTTP on loopback.
    if (const auto paths = node::listener_certificate(https_listener, settings.https, settings.plain_loopback))
      files_certificates = std::make_shared<dannan::listen::Certificates>(*paths);
    if (const auto paths = node::listener_certificate(operations_listener, settings.operations, settings.plain_loopback))
      operations_certificates = std::make_shared<dannan::listen::Certificates>(*paths);
  };
  // The store is made on the Dannan node before it starts, registering Dagda's message types, and
  // ours, before the routes freeze.
  std::unique_ptr<dagda::Node> store;
  spec.prepare = [&](dannan::Node& built) {
    store = std::make_unique<dagda::Node>(built.context(), wrap, store_key, std::move(store_options));
    names::TenantWitness::add_route(built.context().routes());
  };

  std::unique_ptr<serve::Spool> spool;
  std::unique_ptr<serve::SpoolOpener> spool_opener;
  // Shared with the loader's observer, which may be running on another thread as the program stops.
  std::shared_ptr<names::Namespace> paths;
  std::unique_ptr<names::TenantLoader> tenants;
  std::unique_ptr<names::TenantWitness> witness;
  std::unique_ptr<names::TenantIntake> intake;
  std::unique_ptr<serve::StoreReads> file_reads;
  std::unique_ptr<serve::Files> files;
  std::unique_ptr<serve::Uploads> uploads;
  std::unique_ptr<serve::AdminApi> admin_api;
  // The admin kit, in the order made: each is read by those after it.
  std::shared_ptr<dannan::admin::TokenVerifier> tokens;
  // Lugh's side, made only where an issuer is trusted: its keys, the check, and both kinds of token.
  std::unique_ptr<lugh::client::RelyingParty> issuers;
  std::unique_ptr<lugh::client::AdminVerifier> issued;
  std::unique_ptr<dannan::admin::FirstOf> callers;
  std::unique_ptr<dannan::admin::Api> kit;
  std::unique_ptr<dannan::admin::DannanRoutes> dannan_routes;
  const auto members_spec = dannan::admin::cluster_spec();
  std::unique_ptr<dannan::admin::VectorSource<dannan::admin::ClusterMember>> members;
  std::unique_ptr<dannan::http::StaticSite> console_site;
  std::unique_ptr<dannan::admin::Common> common;
  std::unique_ptr<dannan::listen::StreamListener> files_accepting;
  std::unique_ptr<dannan::listen::StreamListener> operations_accepting;
  std::unique_ptr<dannan::http::Server> files_server;
  // Shared so that a drain may hold it weakly (aonbharr/serve/drain.h); this is its one owner.
  std::shared_ptr<dannan::http::Server> operations_server;

  return dannan::supervise::run_node_program(argc, argv, crypto.suite(), spec, [&](dannan::supervise::Program& program) {
    auto& context = program.context();
    auto log = program.logger("aonbharr.node");
    // Reverse order of making: the servers, each stopped with its listener, which cuts what a drain
    // left; what answers on them; then the intake, the witness, the loader, the namespace it tells, the
    // spool's opener, the spool and the store.
    program.on_stop([&] {
      if (files_server) files_server->stop();
      if (files_accepting) files_accepting->stop();
      if (operations_server) operations_server->stop();
      if (operations_accepting) operations_accepting->stop();
      files_server.reset();
      operations_server.reset();
      files_accepting.reset();
      operations_accepting.reset();
      common.reset();
      console_site.reset();
      members.reset();
      dannan_routes.reset();
      kit.reset();
      callers.reset();
      issued.reset();
      if (issuers) issuers->stop();
      issuers.reset();
      tokens.reset();
      if (admin_api) admin_api->stop();
      admin_api.reset();
      if (uploads) uploads->stop();
      uploads.reset();
      if (files) files->stop();
      files.reset();
      file_reads.reset();
      if (intake) intake->stop();
      intake.reset();
      if (witness) witness->stop();
      witness.reset();
      if (tenants) tenants->stop();
      tenants.reset();
      if (paths) paths->stop();
      paths.reset();
      if (spool_opener) spool_opener->stop();
      spool_opener.reset();
      spool.reset();
      if (store) store->stop();
      store.reset();
    });
    store->context().require_version(dagda::context_version);
    log.warn("the store's key is derived from the cluster key file loaded as version 1, Dagda's bridge until its data is re-sealed");
    context.readiness().set(readiness_check, dannan::status::Health::not_ready, "not listening yet");

    // Degraded, not not-ready, while no upload can be taken: the node still serves files.
    context.readiness().set(uploads_check, dannan::status::Health::degraded, "the spool is not emptied yet");
    spool = std::make_unique<serve::Spool>(disk, context.workers(), context.time().source(), program.logger("aonbharr.spool"), spool_options);
    spool_opener = std::make_unique<serve::SpoolOpener>(
        *spool, context.time().executor(), context.time().source(), program.logger("aonbharr.spool"), [&context](const serve::Spool::Emptied& emptied) {
          node::publish_uploads(context.status(), emptied);
          const bool done = emptied.end == serve::SpoolEnd::done;
          context.readiness().set(uploads_check, done ? dannan::status::Health::ready : dannan::status::Health::degraded,
                                  done ? std::string() : "no upload is taken: " + emptied.why);
        });
    spool_opener->start();

    // Not ready until the tenants are loaded and each can be read here. The verdict's state is the
    // observer's alone, on the namespace's strand.
    context.readiness().set(paths_check, dannan::status::Health::not_ready, "the tenants are not loaded yet");
    paths = std::make_shared<names::Namespace>(store->context(), context.time().executor(), context.time().source(), program.logger("aonbharr.names"),
                                               names::NamespaceOptions{},
                                               [&context, health = names::PathsHealth{}](const std::map<std::string, names::SpaceState>& states) mutable {
                                                 node::publish_paths(context.status(), states);
                                                 const auto verdict = health.judge(states);
                                                 context.readiness().set(paths_check, verdict.health, verdict.reason);
                                               });

    // Not ready until the first whole load, nor while the records are over their bound; retrying
    // with a snapshot in force stays ready.
    context.readiness().set(tenants_check, dannan::status::Health::not_ready, "the tenants are not loaded yet");
    tenants = std::make_unique<names::TenantLoader>(store->context(), context.time().executor(), context.time().source(), program.logger("aonbharr.tenants"),
                                                    tenant_loader_options,
                                                    [&context, paths](const names::LoaderState& state, std::shared_ptr<const names::Tenants> snapshot) {
                                                      node::publish_tenants(context.status(), state, snapshot.get());
                                                      if (snapshot) paths->follow(snapshot);
                                                      if (state.phase == names::LoaderPhase::over_bound)
                                                        context.readiness().set(tenants_check, dannan::status::Health::not_ready, state.why);
                                                      else if (snapshot)
                                                        context.readiness().set(tenants_check, dannan::status::Health::ready, "");
                                                    });
    tenants->start();

    // Answers the other members whether or not this node changes a tenant.
    witness = std::make_unique<names::TenantWitness>(store->context(), context.nodes(), context.routes(), context.time().executor());

    // The loader sees what this writes as it sees any change.
    names::TenantIntakeOptions intake_options;
    intake_options.request_deadline = settings.write_deadline;
    intake = std::make_unique<names::TenantIntake>(
        store->context(), context.nodes(), *witness, disk, state_path / names::waiting_tenants_directory, context.workers(), context.time().executor(),
        context.time().source(), wall,
        [numbers = std::mt19937_64(std::random_device{}())]() mutable { return std::uniform_real_distribution<double>()(numbers); },
        program.logger("aonbharr.intake"), intake_options);
    const auto stand_downs = state_path / node::waiting_stand_downs_directory;
    stand_down_left(context, disk, stand_downs, log);
    intake->take_up();

    const auto current = [&loader = *tenants] { return loader.current(); };
    serve::FilesOptions files_options;
    files_options.line_bytes = settings.header_line_bytes;
    file_reads = std::make_unique<serve::StoreReads>(store->context());
    files = std::make_unique<serve::Files>(*file_reads, *paths, current, context.time().executor(), program.logger("aonbharr.files"), files_options);
    serve::UploadsOptions uploads_options;
    uploads_options.extent_bytes = extent_bytes;
    uploads_options.line_bytes = settings.header_line_bytes;
    uploads_options.writing_max = settings.writing_max;
    uploads = std::make_unique<serve::Uploads>(
        store->context(), *paths, *spool, current, context.time().executor(), context.time().source(), wall,
        [&entropy = crypto.suite().entropy] {
          names::UploadId id{};
          while (std::all_of(id.begin(), id.end(), [](uint8_t b) { return b == 0; })) entropy.fill(id);
          return id;
        },
        program.logger("aonbharr.uploads"), uploads_options);
    const auto write = [&written = *intake](names::TenantWrite asked, boost::asio::any_io_executor on, std::function<void(names::TenantWritten)> done) {
      written.request(std::move(asked), std::move(on), std::move(done));
    };
    const auto not_loaded = [&loader = *tenants] { return node::tenants_not_loaded(loader.state()); };
    admin_api = std::make_unique<serve::AdminApi>(*paths, current, not_loaded, write, settings.admin, program.logger("aonbharr.api"));

    const std::string version = aonbharr::version;
    context.nodes().advertise(node::version_advert, dannan::net::Bytes(version.begin(), version.end()));
    tokens = std::make_shared<dannan::admin::TokenVerifier>(configured_tokens, sha3_256);
    // The suite's lists, and nothing classical (P0).
    dannan::listen::TlsTuning tuning;
    tuning.groups = crypto.suite().tls.groups;
    tuning.signature_algorithms = crypto.suite().tls.signature_algorithms;
    dannan::admin::Verifier* asked = tokens.get();
    if (!settings.admin_issuers.empty()) {
      lugh::client::RelyingParty::Settings trusted;
      trusted.issuers = settings.admin_issuers;
      trusted.audience = service;
      if (settings.admin_issuer_ca) trusted.ca_path = settings.admin_issuer_ca->string();
      trusted.tls = node::issuer_tuning(tuning, program.logger("aonbharr.issuers"), settings.issuer_groups, settings.issuer_peer);
      issuers = std::make_unique<lugh::client::RelyingParty>(program.io(), std::move(trusted), context.time().source(), wall, environment);
      issued = std::make_unique<lugh::client::AdminVerifier>(issuers->verifier(), service);
      callers = std::make_unique<dannan::admin::FirstOf>(std::vector<dannan::admin::FirstOf::Entry>{{*tokens, {}}, {*issued, {}}});
      asked = callers.get();
      issuers->start();
    } else if (tokens->size() == 0) {
      log.info("no admin.tokens and no admin.issuers: the admin API resolves no caller, and answers 401 to all that needs one");
    }
    dannan::admin::ApiOptions kit_options;
    kit_options.service = service;
    kit_options.version = version;
    kit_options.cors_origins = settings.admin_origins;
    kit_options.deadline = settings.admin_deadline;
    kit_options.transfer = settings.admin_transfer;
    kit_options.body_bytes = settings.admin.body_bytes;
    kit_options.page_ceiling = settings.admin.bounds.limit_max;
    kit_options.page_default = settings.admin.bounds.limit_default;
    kit_options.schemas = serve::admin_schemas();
    kit = std::make_unique<dannan::admin::Api>(kit_options, *asked, context.time().source(), wall, context.time().executor(), program.logger("aonbharr.api"));
    admin_api->add_routes(*kit);
    dannan_routes = std::make_unique<dannan::admin::DannanRoutes>(
        *kit, context.nodes(), context.hlc(), context.time().source(), wall, [&joined = program.node()] { return joined.votes(); }, clock_offset_bound);
    members = std::make_unique<dannan::admin::VectorSource<dannan::admin::ClusterMember>>(
        members_spec, [&agreed = *dannan_routes, &nodes = context.nodes()] { return node::cluster_members(agreed.members(), nodes.roster()); });
    dannan::admin::CommonOptions common_options;
    common_options.cluster_id = dannan::identity::to_string(cluster_id);
    common_options.node_id = dannan::identity::to_string(context.nodes().self().id);
    common_options.version = version;
    if (console) {
      dannan::http::StaticSiteOptions site;
      site.root = console->root;
      site.immutable_prefix = "/";
      console_site = std::make_unique<dannan::http::StaticSite>(site, disk);
      common_options.manifest = console->manifest;
      common_options.module_prefix = console->prefix;
    }
    common = std::make_unique<dannan::admin::Common>(
        common_options, *kit, context.time().source(), [&readiness = context.readiness()] { return node::admin_readiness(readiness); },
        [&readiness = context.readiness()] { return node::admin_checks(readiness); }, *members, console_site.get());

    // Two servers, as the operations server's own paths would be taken from every tenant. Neither is
    // given the readiness, whose /health the server would answer itself: a tenant's there, the kit's here.
    const auto executor = program.io().get_executor();
    dannan::http::ServerOptions bounds;
    bounds.time = &context.time().source();
    bounds.header_bytes = settings.header_bytes;
    dannan::http::Router files_routes;
    files->add_routes(files_routes);
    uploads->add_routes(files_routes);
    files_server = std::make_unique<dannan::http::Server>(executor, bounds, std::move(files_routes), nullptr, program.logger("aonbharr.http"));
    dannan::http::Router operations_routes;
    kit->install(operations_routes);
    common->install(operations_routes);
    // What the operations server refuses itself is said in the admin API's envelope.
    auto operations_bounds = bounds;
    operations_bounds.error_body = kit->error_body();
    operations_server =
        std::make_shared<dannan::http::Server>(executor, operations_bounds, std::move(operations_routes), nullptr, program.logger("aonbharr.http"));
    program.on_drain(
        [&](dannan::contract::Deadline, std::function<void()> done) { serve::drain(*files_server, *uploads, operations_server, std::move(done)); });

    // A plain listener is a relaxation in use, WARNed at each start; a refused one stopped the read.
    if (!files_certificates) (void)settings.plain_loopback.admit(log, settings.https.address, "plain HTTP on " + std::string(https_listener));
    if (!operations_certificates) (void)settings.plain_loopback.admit(log, settings.operations.address, "plain HTTP on " + std::string(operations_listener));
    operations_accepting = std::make_unique<dannan::listen::StreamListener>(
        program.io(), node::listener_config(operations_listener, settings.operations, operations_certificates, tuning), &context.time().source());
    files_accepting = std::make_unique<dannan::listen::StreamListener>(
        program.io(), node::listener_config(https_listener, settings.https, files_certificates, tuning), &context.time().source());
    operations_server->serve(*operations_accepting);
    files_server->serve(*files_accepting);

    // By value: the start step's locals are gone when a reload comes.
    program.on_reload([&, log, stand_downs] {
      stand_down_left(context, disk, stand_downs, log);
      if (intake) intake->take_up();
      read_again(context, https_listener, files_certificates, log);
      read_again(context, operations_listener, operations_certificates, log);
      tokens_again(context, tokens, log);
    });
    context.readiness().set(readiness_check, dannan::status::Health::ready, "");
    log.info(std::string("aonbharrd ") + aonbharr::version + " is up: files on port " + std::to_string(files_accepting->port()) + ", operations on port " +
             std::to_string(operations_accepting->port()));
  });
}
