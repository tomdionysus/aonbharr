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
// The skeleton serves nothing yet: its readiness check `aonbharr.serve` says so, and the node joins
// its cluster, opens its store, loads the tenants (`aonbharr.tenants`) and follows their paths
// (`aonbharr.paths`). It refuses to start when a linked library is not the version its headers say
// (aonbharr/node/versions.h).

#include <cstdio>
#include <exception>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include "aonbharr/names/namespace.h"
#include "aonbharr/names/paths_health.h"
#include "aonbharr/names/tenant_loader.h"
#include "aonbharr/node/settings.h"
#include "aonbharr/node/versions.h"
#include "aonbharr/version.h"
#include "dagda/context.h"
#include "dagda/node.h"
#include "dannan/supervise/node_program.h"

namespace {

constexpr const char* readiness_check = "aonbharr.serve";
constexpr const char* tenants_check = "aonbharr.tenants";
constexpr const char* paths_check = "aonbharr.paths";

}  // namespace

int main(int argc, char** argv) {
  using namespace aonbharr;

  try {
    node::require_linked(node::linked_libraries());
  } catch (const std::exception& error) {
    std::fprintf(stderr, "aonbharrd: %s\n", error.what());
    return 1;
  }

  dannan::supervise::ProgramSpec spec;
  spec.name = "aonbharrd";
  spec.prefix = std::string(node::settings_prefix);
  spec.version = aonbharr::version;
  spec.default_config = node::default_config;
  spec.settings = [](dannan::config::Reader& reader) { node::add_settings(reader); };

  // Read and checked before any node is built, so a setting that cannot be used stops the start
  // (exit 2), naming it.
  node::NodeSettings settings;
  dagda::NodeOptions store_options;
  spec.configure = [&](const dannan::config::Settings& read, dannan::NodeConfig& config) {
    node::require_node(read, config);
    settings = node::node_settings(read);
    store_options = node::store_options(read, config);
  };
  // The store is made on the Dannan node before it starts, registering Dagda's message types before
  // the routes freeze.
  std::unique_ptr<dagda::Node> store;
  spec.prepare = [&](dannan::Node& built) { store = std::make_unique<dagda::Node>(built.context(), std::move(store_options)); };

  // Shared with the loader's observer, which may be running on another thread as the program stops.
  std::shared_ptr<names::Namespace> paths;
  std::unique_ptr<names::TenantLoader> tenants;

  return dannan::supervise::run_node_program(argc, argv, spec, [&](dannan::supervise::Program& program) {
    auto& context = program.context();
    auto log = program.logger("aonbharr.node");
    // Reverse order of making: the loader, the namespace it tells, then the store both read.
    program.on_stop([&] {
      if (tenants) tenants->stop();
      tenants.reset();
      if (paths) paths->stop();
      paths.reset();
      if (store) store->stop();
      store.reset();
    });
    store->context().require_version(dagda::context_version);
    context.readiness().set(readiness_check, dannan::status::Health::not_ready, "nothing is served yet");

    // Not ready until the tenants are loaded and each can be read here. The verdict's state is the
    // observer's alone, on the namespace's strand.
    context.readiness().set(paths_check, dannan::status::Health::not_ready, "the tenants are not loaded yet");
    paths = std::make_shared<names::Namespace>(store->context(), context.time().executor(), context.time().source(), program.logger("aonbharr.names"),
                                               names::NamespaceOptions{},
                                               [&context, health = names::PathsHealth{}](const std::map<std::string, names::SpaceState>& states) mutable {
                                                 const auto verdict = health.judge(states);
                                                 context.readiness().set(paths_check, verdict.health, verdict.reason);
                                               });

    // Not ready until the first whole load, nor while the records are over their bound; retrying
    // with a snapshot in force stays ready.
    context.readiness().set(tenants_check, dannan::status::Health::not_ready, "the tenants are not loaded yet");
    tenants = std::make_unique<names::TenantLoader>(store->context(), context.time().executor(), context.time().source(), program.logger("aonbharr.tenants"),
                                                    names::TenantLoaderOptions{},
                                                    [&context, paths](const names::LoaderState& state, std::shared_ptr<const names::Tenants> snapshot) {
                                                      if (snapshot) paths->follow(snapshot);
                                                      if (state.phase == names::LoaderPhase::over_bound)
                                                        context.readiness().set(tenants_check, dannan::status::Health::not_ready, state.why);
                                                      else if (snapshot)
                                                        context.readiness().set(tenants_check, dannan::status::Health::ready, "");
                                                    });
    tenants->start();
    log.info(std::string("aonbharrd ") + aonbharr::version + " is up; nothing is served yet");
  });
}
