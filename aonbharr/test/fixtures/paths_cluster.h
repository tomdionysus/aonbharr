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
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aonbharr/names/adopt.h"
#include "aonbharr/names/namespace.h"
#include "dagda/context.h"
#include "dagda/test/fixtures/sim_nodes.h"
#include "dannan/contract/time_source.h"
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

// The time it is given, telling a test of each reading before it is answered. The namespace reads it
// once as a put is asked, once before the put reads its path, and once before each commit it hands to
// the store, so what a test does at a reading comes between two of a put's steps, with no race.
class ToldTime final : public dannan::contract::TimeSource {
 public:
  explicit ToldTime(const dannan::contract::TimeSource& of) : _of(of) {}

  // The readings from now on, counted from 1; none told for an empty one.
  void tell(std::function<void(std::size_t)> reader) {
    _reader = std::move(reader);
    _readings = 0;
  }
  dannan::contract::TimePoint now() const noexcept override {
    if (_reader) _reader(++_readings);
    return _of.now();
  }
  std::chrono::milliseconds wake_within(std::chrono::milliseconds remaining) const noexcept override { return _of.wake_within(remaining); }
  uint64_t watch(std::function<void()> moved) const override { return _of.watch(std::move(moved)); }
  void unwatch(uint64_t id) const noexcept override { _of.unwatch(id); }

 private:
  const dannan::contract::TimeSource& _of;
  std::function<void(std::size_t)> _reader;
  mutable std::size_t _readings = 0;
};
inline constexpr std::size_t commit_reading = 3;  // the first commit's, of a put asked for once

// How long a silent peer is still counted as active: the simulated nodes' own, and one no test's cut outlasts.
inline constexpr std::chrono::milliseconds soon_dropped{2000};
inline constexpr std::chrono::milliseconds long_counted{120000};

// The copies kept of each file unless storage.data.replicas says otherwise.
inline const size_t default_replicas = dagda::store::DistributedStoreOptions{}.replication;

// A cluster of `size` simulated stores and a namespace on node 0, following nobody yet.
class PathsCluster {
 public:
  explicit PathsCluster(size_t size = 1, NamespaceOptions options = {}, std::chrono::milliseconds dead_after = soon_dropped, size_t replicas = default_replicas)
      : world(11), nodes(world, size, faults(), 0, 0, false), stores(nodes, with_data(dead_after, replicas)), names_options(options) {
    nodes.configure = [of = nodes.configure, dead_after](size_t i, dannan::NodeConfig& config) {
      if (of) of(i, config);
      config.dead_after = dead_after;
    };
    nodes.start_all();
    EXPECT_TRUE(dagda::test::run_paced(world, [&] { return everyone_knows_everyone(nodes); }));
    make_names();
  }
  ~PathsCluster() { names->stop(); }

  // Node 0 stopped and started again with its state kept, and a new namespace on it, following nobody yet.
  void restart_first() {
    names->stop();
    names.reset();
    nodes.restart(0);
    make_names();
  }

  // Whether a node counts no other as active: later than the cut itself, as silence is judged by its length.
  bool sees_no_peer(size_t node) {
    const auto active = nodes.node(node).context().nodes().active();
    return std::all_of(active.begin(), active.end(), [&](const auto& record) { return record.id == nodes.id(node); });
  }
  bool comes_to_see_no_peer(size_t node) {
    return until([&] { return sees_no_peer(node); }, std::chrono::seconds(90));
  }

  static NetworkFaults faults() {
    NetworkFaults out;
    out.max_delay_ms = 5;
    return out;
  }
  static dagda::test::SimStoreOptions with_data(std::chrono::milliseconds dead_after = soon_dropped, size_t replicas = default_replicas) {
    dagda::test::SimStoreOptions out;
    out.keeps_backend = true;
    out.configure = [dead_after, replicas](size_t, dagda::NodeOptions& node) {
      node.exchange.dead_after = dead_after;
      node.store.replication = replicas;
    };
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
  // The tenant's space is opened on the peers too, as every member's own namespace opens it: a peer that has
  // not opened a space holds none of its commits.
  bool serves(const std::string& tenant) {
    (void)open_on_peers(tenant);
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
  // As an upload would write it: each with an upload id of its own.
  Entry entry(std::string_view text, size_t node = 0) {
    Entry out;
    out.content = object(text, node);
    out.media_type = "text/plain";
    out.modified = 1'700'000'000;
    out.principal = "tester";
    out.upload.fill(0x66);
    out.upload[0] = ++entries_made;
    return out;
  }

  Lookup lookup(const std::string& tenant, const std::string& path) {
    const auto got = call<Lookup>(world, [&](auto executor, auto done) { names->lookup(tenant, path, executor, done); });
    EXPECT_TRUE(got) << "the lookup never answered";
    return got.value_or(Lookup{});
  }
  PathWrite put(const std::string& tenant, const std::string& path, const Entry& value, std::optional<PathBase> base = std::nullopt) {
    const auto got = call<PathWrite>(world, [&](auto executor, auto done) { names->put(tenant, path, value, base, executor, done); });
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

  // The space as a node's store holds it, beside the namespace; one open there already is as good.
  dagda::heads::SpaceId open(size_t node, const std::string& tenant) {
    const auto opened = call<dagda::SpaceOpened>(
        world, [&](auto executor, auto done) { stores.api(node).registers().open(paths_space(tenant), register_options(), deadline, executor, done); });
    EXPECT_TRUE(opened && (opened->opened || is_open_here(stores.api(node), opened->space, world.io.get_executor())))
        << (opened ? opened->why : "never answered");
    return opened ? opened->space : dagda::heads::SpaceId{};
  }
  // On every node but the first, which are a majority of three without it: a space written before node 0 opens it.
  dagda::heads::SpaceId open_on_peers(const std::string& tenant) {
    dagda::heads::SpaceId space{};
    for (size_t node = 1; node < nodes.size(); ++node) space = open(node, tenant);
    return space;
  }
  void commit(size_t node, const dagda::heads::SpaceId& space, std::vector<RegisterOp> ops) {
    const auto written = call<dagda::RegisterEvidence>(
        world, [&](auto executor, auto done) { stores.api(node).registers().commit(space, std::move(ops), deadline, executor, done); });
    ASSERT_TRUE(written);
    ASSERT_TRUE(written->mutation.finished) << written->mutation.why;
  }

  // Whether a node's own store answers that a path holds `wanted`, or, for none, that it holds nothing; no answer is
  // neither. A converged read first, as a member catching up makes: without maintenance, which these stores run
  // without, a head a peer took is not read until one.
  bool holds(size_t node, const dagda::heads::SpaceId& space, const std::string& path, const std::optional<Entry>& wanted) {
    const auto head = call<dagda::HeadReadEvidence>(
        world, [&](auto executor, auto done) { stores.api(node).heads().read(space, dagda::HeadRead::converged, deadline, executor, done); });
    if (head && head->finished && !head->view) return !wanted;
    const auto got =
        call<dagda::RegisterRead>(world, [&](auto executor, auto done) { stores.api(node).registers().get(space, path, deadline, executor, done); });
    if (!got || !got->finished) return false;
    if (!got->value || got->value->tombstone) return !wanted;
    return wanted && entry_of(*got->value) == *wanted;
  }

  // A commit handed to node 0's store and not waited for: it is made before whatever the store is
  // asked next. The space is one open there.
  using Queued = std::shared_ptr<std::optional<dagda::RegisterEvidence>>;
  Queued queue(const dagda::heads::SpaceId& space, std::vector<RegisterOp> ops) {
    auto made = std::make_shared<std::optional<dagda::RegisterEvidence>>();
    stores.api(0).registers().commit(space, std::move(ops), deadline, world.io.get_executor(),
                                     [made](dagda::RegisterEvidence evidence) { *made = std::move(evidence); });
    return made;
  }
  bool was_made(const Queued& queued) {
    return until([&] { return queued->has_value(); }) && (*queued)->mutation.finished;
  }
  // The space the namespace opened on node 0: a second open is refused, and names it.
  dagda::heads::SpaceId space_of(const std::string& tenant) {
    const auto opened = call<dagda::SpaceOpened>(
        world, [&](auto executor, auto done) { stores.api(0).registers().open(paths_space(tenant), register_options(), deadline, executor, done); });
    EXPECT_TRUE(opened);
    return opened ? opened->space : dagda::heads::SpaceId{};
  }

  dannan::test::SteppedTime time;  // first, as the stores' end runs the world, and what is left there may still wait on it
  ToldTime clock{time};            // the namespace's
  World world;
  SimNodes nodes;
  dagda::test::SimStore stores;
  std::vector<std::map<std::string, SpaceState>> told;  // what the namespace's observer was told, in order
  NamespaceOptions names_options;
  std::unique_ptr<Namespace> names;
  uint8_t entries_made = 0;

 private:
  void make_names() {
    names = std::make_unique<Namespace>(stores.api(0), world.io.get_executor(), clock,
                                        dannan::status::ScopedLogger(std::make_shared<dannan::status::NullSink>(), "aonbharr.names"), names_options,
                                        [this](const std::map<std::string, SpaceState>& states) { told.push_back(states); });
  }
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
