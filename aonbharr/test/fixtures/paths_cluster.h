//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// A simulated cluster of Dagda stores with a data pool, and the namespace of tenants' paths on its
// first node: what the tests of the namespace, and of everything that serves from it, stand on. The
// world is stepped by the test's thread, paced to real time as Dagda's own threads need.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aonbharr/names/namespace.h"
#include "dagda/context.h"
#include "dagda/test/fixtures/sim_nodes.h"
#include "dannan/status/log.h"
#include "dannan/test/fixtures/stepped_time.h"

namespace aonbharr::names::test {

using dagda::Context;
using dagda::heads::RegisterOp;
using dannan::test::sim::NetworkFaults;
using dannan::test::sim::SimNodes;
using dannan::test::sim::World;

inline constexpr std::chrono::milliseconds deadline{10000};

template <class T, class Start>
std::optional<T> call(World& world, Start&& start) {
  auto result = std::make_shared<std::optional<T>>();
  start(world.io.get_executor(), [result](T value) { *result = std::move(value); });
  if (!dagda::test::run_paced(world, [&] { return result->has_value(); })) return std::nullopt;
  return *result;
}

inline bool everyone_knows_everyone(SimNodes& nodes) {
  for (size_t i = 0; i < nodes.size(); ++i) {
    if (!nodes.up(i)) return false;
    const auto roster = nodes.node(i).context().nodes().active();
    for (size_t j = 0; j < nodes.size(); ++j)
      if (i != j && std::none_of(roster.begin(), roster.end(), [&](const auto& record) { return record.id == nodes.id(j); })) return false;
  }
  return true;
}

inline dagda::store::Bytes bytes(std::string_view text) { return dagda::store::Bytes(text.begin(), text.end()); }

// Tenants as the loader would publish them: each id with its bound on paths.
inline std::shared_ptr<const Tenants> tenants(std::vector<std::pair<std::string, uint64_t>> bounds) {
  auto out = std::make_shared<Tenants>();
  for (auto& [id, entries_max] : bounds) {
    Tenant tenant;
    tenant.hosts = {id + ".org"};
    tenant.entries_max = entries_max;
    tenant.upload_max = 1 << 20;
    tenant.index = "index.html";
    out->records.emplace(std::move(id), std::move(tenant));
  }
  out->hosts = HostTable(out->records);
  return out;
}

// A cluster of `size` simulated stores and a namespace on node 0, following nobody yet.
class PathsCluster {
 public:
  explicit PathsCluster(size_t size = 1, NamespaceOptions options = {}) : world(11), nodes(world, size, faults(), 0, 0, false), stores(nodes, with_data()) {
    nodes.start_all();
    EXPECT_TRUE(dagda::test::run_paced(world, [&] { return everyone_knows_everyone(nodes); }));
    names =
        std::make_unique<Namespace>(stores.api(0), world.io.get_executor(), time, dannan::status::ScopedLogger(dannan::status::null_sink(), "aonbharr.names"),
                                    options, [this](const std::map<std::string, SpaceState>& states) { told.push_back(states); });
  }
  ~PathsCluster() { names->stop(); }

  static NetworkFaults faults() {
    NetworkFaults out;
    out.max_delay_ms = 5;
    return out;
  }
  static dagda::test::SimStoreOptions with_data() {
    dagda::test::SimStoreOptions out;
    out.keeps_backend = true;
    return out;
  }

  template <class Done>
  bool until(Done&& done, std::chrono::milliseconds bound = std::chrono::seconds(30)) {
    return dagda::test::run_paced(world, std::forward<Done>(done), bound);
  }
  void run_for(std::chrono::milliseconds length) {
    until([] { return false; }, length);
  }

  SpaceState state(const std::string& tenant) const {
    const auto all = names->states();
    const auto found = all.find(tenant);
    return found == all.end() ? SpaceState{} : found->second;
  }
  std::string describe(const std::string& tenant) const {
    const auto now = state(tenant);
    return "phase " + std::to_string(static_cast<int>(now.phase)) + ", entries " + std::to_string(now.entries) + ", failures " + std::to_string(now.failures) +
           ", why " + now.why;
  }
  bool serves(const std::string& tenant) {
    return until([&] { return state(tenant).phase == SpacePhase::serving && state(tenant).writable; });
  }
  bool counts(const std::string& tenant, uint64_t entries) {
    return until([&] { return state(tenant).writable && state(tenant).entries == entries; });
  }

  // An object written on a node, as an entry's representation.
  Representation object(std::string_view text, size_t node = 0) {
    dagda::WriteOptions options;
    options.ack_level = dagda::Durability::persisted;
    const auto written = call<dagda::store::WriteEvidence>(
        world, [&](auto executor, auto done) { stores.api(node).objects().write(bytes(text), options, deadline, executor, done); });
    EXPECT_TRUE(written && written->met);
    Representation out;
    if (written) out.id.assign(written->id.bytes.begin(), written->id.bytes.end());
    out.length = text.size();
    return out;
  }
  Entry entry(std::string_view text, size_t node = 0) {
    Entry out;
    out.content = object(text, node);
    out.media_type = "text/plain";
    out.modified = 1'700'000'000;
    out.principal = "tester";
    return out;
  }

  Lookup lookup(const std::string& tenant, const std::string& path) {
    const auto got = call<Lookup>(world, [&](auto executor, auto done) { names->lookup(tenant, path, executor, done); });
    EXPECT_TRUE(got) << "the lookup never answered";
    return got.value_or(Lookup{});
  }
  PathWrite put(const std::string& tenant, const std::string& path, const Entry& value) {
    const auto got = call<PathWrite>(world, [&](auto executor, auto done) { names->put(tenant, path, value, executor, done); });
    EXPECT_TRUE(got) << "the put never answered";
    return got.value_or(PathWrite{});
  }
  PathWrite remove(const std::string& tenant, const std::string& path) {
    const auto got = call<PathWrite>(world, [&](auto executor, auto done) { names->remove(tenant, path, executor, done); });
    EXPECT_TRUE(got) << "the remove never answered";
    return got.value_or(PathWrite{});
  }
  Listing list(const std::string& tenant, const std::string& prefix, dannan::sched::Cursor<std::string> from = {}) {
    const auto got = call<Listing>(world, [&](auto executor, auto done) { names->list(tenant, prefix, from, executor, done); });
    EXPECT_TRUE(got) << "the listing never answered";
    return got.value_or(Listing{});
  }

  // The space as a node's store holds it, beside the namespace.
  dagda::heads::SpaceId open(size_t node, const std::string& tenant) {
    const auto opened = call<dagda::SpaceOpened>(world, [&](auto executor, auto done) {
      stores.api(node).registers().open(paths_space(tenant), Context::Registers::defaults(), deadline, executor, done);
    });
    EXPECT_TRUE(opened && opened->opened) << (opened ? opened->why : "never answered");
    return opened ? opened->space : dagda::heads::SpaceId{};
  }
  void commit(size_t node, const dagda::heads::SpaceId& space, std::vector<RegisterOp> ops) {
    const auto written = call<dagda::RegisterEvidence>(
        world, [&](auto executor, auto done) { stores.api(node).registers().commit(space, std::move(ops), deadline, executor, done); });
    ASSERT_TRUE(written);
    ASSERT_TRUE(written->mutation.finished) << written->mutation.why;
  }

  dannan::test::SteppedTime time;  // first, as the stores' end runs the world, and what is left there may still wait on it
  World world;
  SimNodes nodes;
  dagda::test::SimStore stores;
  std::vector<std::map<std::string, SpaceState>> told;  // what the namespace's observer was told, in order
  std::unique_ptr<Namespace> names;
};

inline dagda::store::ObjectId id_of(const Representation& object) {
  dagda::store::ObjectId out{};
  std::copy(object.id.begin(), object.id.end(), out.bytes.begin());
  return out;
}

inline RegisterOp put_op(const std::string& path, const Entry& entry) {
  const auto value = encode(entry);
  return RegisterOp::put(path, dagda::store::Bytes(value.begin(), value.end()), {id_of(entry.content)});
}

}  // namespace aonbharr::names::test
