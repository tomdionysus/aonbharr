//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// TODO/2026-12-07-namespace-and-entries.md, "Spaces" and "Reads, writes and bounds" (spec 5.1, 5.2,
// 5.9): a space per tenant, opened when the tenant appears and served no more when it goes; a lookup
// by the index rule, a removed path as absent as one never written; a peer's write read here; a
// register whose refs are not exactly its entry's objects refused; a put answering the version the
// path then holds; the entries_max bound on new paths only; listing by prefix, paged; every
// completion given once, after stop() too. On Dagda's SimStore with a data pool, as a put claims the
// objects it names.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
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

namespace aonbharr::names {
namespace {

using dagda::Context;
using dagda::heads::RegisterOp;
using dannan::test::sim::NetworkFaults;
using dannan::test::sim::SimNodes;
using dannan::test::sim::World;

constexpr std::chrono::milliseconds deadline{10000};

template <class T, class Start>
std::optional<T> call(World& world, Start&& start) {
  auto result = std::make_shared<std::optional<T>>();
  start(world.io.get_executor(), [result](T value) { *result = std::move(value); });
  if (!dagda::test::run_paced(world, [&] { return result->has_value(); })) return std::nullopt;
  return *result;
}

bool everyone_knows_everyone(SimNodes& nodes) {
  for (size_t i = 0; i < nodes.size(); ++i) {
    if (!nodes.up(i)) return false;
    const auto roster = nodes.node(i).context().nodes().active();
    for (size_t j = 0; j < nodes.size(); ++j)
      if (i != j && std::none_of(roster.begin(), roster.end(), [&](const auto& record) { return record.id == nodes.id(j); })) return false;
  }
  return true;
}

dagda::store::Bytes bytes(std::string_view text) { return dagda::store::Bytes(text.begin(), text.end()); }

// Tenants as the loader would publish them: each id with its bound on paths.
std::shared_ptr<const Tenants> tenants(std::vector<std::pair<std::string, uint64_t>> bounds) {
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
class Fixture {
 public:
  explicit Fixture(size_t size = 1, NamespaceOptions options = {}) : world(11), nodes(world, size, faults(), 0, 0, false), stores(nodes, with_data()) {
    nodes.start_all();
    EXPECT_TRUE(dagda::test::run_paced(world, [&] { return everyone_knows_everyone(nodes); }));
    names = std::make_unique<Namespace>(stores.api(0), world.io.get_executor(), time,
                                        dannan::status::ScopedLogger(dannan::status::null_sink(), "aonbharr.names"), options);
  }
  ~Fixture() { names->stop(); }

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

  World world;
  SimNodes nodes;
  dagda::test::SimStore stores;
  dannan::test::SteppedTime time;
  std::unique_ptr<Namespace> names;
};

dagda::store::ObjectId id_of(const Representation& object) {
  dagda::store::ObjectId out{};
  std::copy(object.id.begin(), object.id.end(), out.bytes.begin());
  return out;
}

RegisterOp put_op(const std::string& path, const Entry& entry) {
  const auto value = encode(entry);
  return RegisterOp::put(path, dagda::store::Bytes(value.begin(), value.end()), {id_of(entry.content)});
}

TEST(NamesNamespace, NamesATenantsSpace) { EXPECT_EQ(paths_space("acme"), "aonbharr.paths.acme"); }

TEST(NamesNamespace, ReadsAnEntryOnlyWhenTheRegisterNamesExactlyItsObjects) {
  Entry entry;
  entry.content.id.assign(32, 0x11);
  entry.content.length = 3;
  entry.media_type = "text/plain";
  entry.principal = "tester";
  entry.gzip = Representation{dannan::net::Bytes(32, 0x22), 2, {}};
  const auto content = id_of(entry.content);
  const auto gzip = id_of(*entry.gzip);
  const auto encoded = encode(entry);

  dagda::heads::Register held;
  held.value.assign(encoded.begin(), encoded.end());
  held.refs = {content, gzip};
  EXPECT_EQ(entry_of(held), entry);
  for (const auto& refs : std::vector<std::vector<dagda::store::ObjectId>>{{}, {content}, {gzip, content}, {content, content}, {content, gzip, gzip}}) {
    held.refs = refs;
    EXPECT_THROW(entry_of(held), BadEntry) << refs.size() << " refs";
  }

  // An id that is not Dagda's width matches no ref.
  entry.gzip.reset();
  entry.content.id.assign(48, 0x11);
  const auto wide = encode(entry);
  held.value.assign(wide.begin(), wide.end());
  held.refs = {content};
  EXPECT_THROW(entry_of(held), BadEntry);

  held.value = bytes("not an entry");
  EXPECT_THROW(entry_of(held), BadEntry);
}

TEST(NamesNamespace, ReadsBackWhatItPutAtTheVersionItAnswered) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  EXPECT_EQ(fixture.lookup("acme", "/a.txt").outcome, LookupOutcome::absent);

  const auto entry = fixture.entry("hello");
  const auto written = fixture.put("acme", "/a.txt", entry);
  ASSERT_EQ(written.outcome, WriteOutcome::committed) << written.why;
  EXPECT_TRUE(written.evidence.finished);

  // At once: this node reads its own write.
  const auto found = fixture.lookup("acme", "/a.txt");
  ASSERT_EQ(found.outcome, LookupOutcome::found) << found.why;
  EXPECT_EQ(found.key, "/a.txt");
  EXPECT_EQ(found.entry, std::optional<Entry>(entry));
  EXPECT_EQ(found.version, written.version);

  // The last write wins, with a later version.
  const auto next = fixture.entry("hello again");
  const auto again = fixture.put("acme", "/a.txt", next);
  ASSERT_EQ(again.outcome, WriteOutcome::committed) << again.why;
  EXPECT_GT(again.version, written.version);
  EXPECT_EQ(fixture.lookup("acme", "/a.txt").entry, std::optional<Entry>(next));
}

TEST(NamesNamespace, ARemovedPathIsAbsentAndCanBeWrittenAgain) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto entry = fixture.entry("hello");
  ASSERT_EQ(fixture.put("acme", "/a", entry).outcome, WriteOutcome::committed);
  ASSERT_TRUE(fixture.counts("acme", 1)) << fixture.describe("acme");

  const auto removed = fixture.remove("acme", "/a");
  ASSERT_EQ(removed.outcome, WriteOutcome::committed) << removed.why;
  EXPECT_TRUE(removed.evidence.finished);
  EXPECT_EQ(fixture.lookup("acme", "/a").outcome, LookupOutcome::absent);
  EXPECT_TRUE(fixture.counts("acme", 0)) << fixture.describe("acme");

  EXPECT_EQ(fixture.put("acme", "/a", entry).outcome, WriteOutcome::committed);
  EXPECT_EQ(fixture.lookup("acme", "/a").outcome, LookupOutcome::found);
}

TEST(NamesNamespace, FollowsTheIndexRule) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto index = fixture.entry("the index");
  ASSERT_EQ(fixture.put("acme", "/docs/index.html", index).outcome, WriteOutcome::committed);

  const auto served = fixture.lookup("acme", "/docs/");
  EXPECT_EQ(served.outcome, LookupOutcome::found) << served.why;
  EXPECT_EQ(served.key, "/docs/index.html");
  EXPECT_EQ(served.entry, std::optional<Entry>(index));
  EXPECT_EQ(fixture.lookup("acme", "/docs").outcome, LookupOutcome::redirect);
  EXPECT_EQ(fixture.lookup("acme", "/other/").outcome, LookupOutcome::absent);

  // An entry at the path itself comes before its index.
  const auto own = fixture.entry("itself");
  ASSERT_EQ(fixture.put("acme", "/docs", own).outcome, WriteOutcome::committed);
  const auto found = fixture.lookup("acme", "/docs");
  EXPECT_EQ(found.outcome, LookupOutcome::found);
  EXPECT_EQ(found.entry, std::optional<Entry>(own));
}

TEST(NamesNamespace, ReadsAPeersWriteAndCountsIt) {
  Fixture fixture(2);
  const auto space = fixture.open(1, "acme");
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");

  // Written on the peer after this node's space was read: nothing here asks for it but the watch.
  const auto entry = fixture.entry("from afar", 1);
  fixture.commit(1, space, {put_op("/far", entry)});
  ASSERT_TRUE(fixture.counts("acme", 1)) << fixture.describe("acme");
  const auto found = fixture.lookup("acme", "/far");
  ASSERT_EQ(found.outcome, LookupOutcome::found) << found.why;
  EXPECT_EQ(found.entry, std::optional<Entry>(entry));

  fixture.commit(1, space, {RegisterOp::remove("/far")});
  ASSERT_TRUE(fixture.counts("acme", 0)) << fixture.describe("acme");
  EXPECT_EQ(fixture.lookup("acme", "/far").outcome, LookupOutcome::absent);
}

TEST(NamesNamespace, CountsWhatASpaceAlreadyHeldAPageAtATime) {
  NamespaceOptions options;
  options.page_operations = 2;
  Fixture fixture(2, options);
  const auto space = fixture.open(1, "acme");
  const auto entry = fixture.entry("shared", 1);
  std::vector<RegisterOp> ops;
  for (int i = 0; i < 5; ++i) ops.push_back(put_op("/" + std::to_string(i), entry));
  fixture.commit(1, space, std::move(ops));
  fixture.commit(1, space, {RegisterOp::remove("/4")});

  fixture.names->follow(tenants({{"acme", 10}}));
  EXPECT_TRUE(fixture.counts("acme", 4)) << fixture.describe("acme");
}

TEST(NamesNamespace, RefusesARegisterThatIsNotAnEntry) {
  Fixture fixture(2);
  const auto space = fixture.open(1, "acme");
  const auto entry = fixture.entry("named", 1);
  const auto value = encode(entry);
  fixture.commit(1, space, {RegisterOp::put("/garbage", bytes("garbage")), RegisterOp::put("/unnamed", dagda::store::Bytes(value.begin(), value.end()))});
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.counts("acme", 2)) << fixture.describe("acme");

  for (const std::string path : {"/garbage", "/unnamed"}) {
    const auto got = fixture.lookup("acme", path);
    EXPECT_EQ(got.outcome, LookupOutcome::refused) << path;
    EXPECT_FALSE(got.why.empty()) << path;
    EXPECT_FALSE(got.entry) << path;
  }
  const auto listed = fixture.list("acme", "/");
  ASSERT_TRUE(listed.finished) << listed.why;
  ASSERT_EQ(listed.page.items.size(), 2u);
  EXPECT_FALSE(listed.page.items[0].entry);
  EXPECT_FALSE(listed.page.items[0].why.empty());
}

TEST(NamesNamespace, RefusesANewPathPastTheTenantsBoundAndNoOther) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 2}, {"other", 2}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  ASSERT_TRUE(fixture.serves("other")) << fixture.describe("other");
  const auto entry = fixture.entry("hello");
  ASSERT_EQ(fixture.put("acme", "/a", entry).outcome, WriteOutcome::committed);

  // Two at once for the last place, neither yet counted: one is admitted.
  std::vector<PathWrite> answers;
  for (const std::string path : {"/b", "/c"})
    fixture.names->put("acme", path, entry, fixture.world.io.get_executor(), [&](PathWrite answer) { answers.push_back(std::move(answer)); });
  ASSERT_TRUE(fixture.until([&] { return answers.size() == 2; }));
  EXPECT_EQ(std::count_if(answers.begin(), answers.end(), [](const auto& answer) { return answer.outcome == WriteOutcome::committed; }), 1);
  EXPECT_EQ(std::count_if(answers.begin(), answers.end(), [](const auto& answer) { return answer.outcome == WriteOutcome::full; }), 1);

  // At the bound: a path held is written over, a new one is not, and another tenant is untouched.
  EXPECT_EQ(fixture.put("acme", "/a", fixture.entry("changed")).outcome, WriteOutcome::committed);
  EXPECT_EQ(fixture.put("acme", "/d", entry).outcome, WriteOutcome::full);
  EXPECT_EQ(fixture.lookup("acme", "/d").outcome, LookupOutcome::absent);
  EXPECT_EQ(fixture.put("other", "/d", entry).outcome, WriteOutcome::committed);

  // A remove makes room, and so does a larger bound.
  ASSERT_EQ(fixture.remove("acme", "/a").outcome, WriteOutcome::committed);
  ASSERT_TRUE(fixture.counts("acme", 1)) << fixture.describe("acme");
  EXPECT_EQ(fixture.put("acme", "/d", entry).outcome, WriteOutcome::committed);
  ASSERT_EQ(fixture.put("acme", "/e", entry).outcome, WriteOutcome::full);
  fixture.names->follow(tenants({{"acme", 3}, {"other", 2}}));
  EXPECT_EQ(fixture.put("acme", "/e", entry).outcome, WriteOutcome::committed);
}

TEST(NamesNamespace, ThrowsForAnEntryThatCannotBeStored) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto ignore = [](PathWrite) { FAIL() << "a refused put answered"; };
  auto entry = fixture.entry("hello");
  entry.media_type = "";
  EXPECT_THROW(fixture.names->put("acme", "/a", entry, fixture.world.io.get_executor(), ignore), BadEntry);
  entry = fixture.entry("hello");
  entry.content.id.assign(48, 0x11);
  EXPECT_THROW(fixture.names->put("acme", "/a", entry, fixture.world.io.get_executor(), ignore), BadEntry);
}

TEST(NamesNamespace, ListsUnderAPrefixAPageAtATime) {
  NamespaceOptions options;
  options.page_operations = 2;
  Fixture fixture(1, options);
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto entry = fixture.entry("hello");
  for (const std::string path : {"/a/1", "/a/2", "/a/3", "/a/4", "/b/1"}) ASSERT_EQ(fixture.put("acme", path, entry).outcome, WriteOutcome::committed);
  ASSERT_EQ(fixture.remove("acme", "/a/2").outcome, WriteOutcome::committed);

  std::vector<std::string> paths;
  dannan::sched::Cursor<std::string> from;
  for (int page = 0; page < 10; ++page) {
    const auto listed = fixture.list("acme", "/a/", from);
    ASSERT_TRUE(listed.finished) << listed.why;
    EXPECT_LE(listed.page.items.size(), 2u);
    for (const auto& item : listed.page.items) {
      paths.push_back(item.path);
      EXPECT_EQ(item.entry, std::optional<Entry>(entry));
    }
    if (listed.page.complete()) break;
    from = listed.page.next;
  }
  EXPECT_EQ(paths, (std::vector<std::string>{"/a/1", "/a/3", "/a/4"}));
}

TEST(NamesNamespace, ServesATenantOnlyWhileItIsThere) {
  Fixture fixture;
  EXPECT_EQ(fixture.lookup("acme", "/a").outcome, LookupOutcome::unavailable);
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto entry = fixture.entry("hello");
  ASSERT_EQ(fixture.put("acme", "/a", entry).outcome, WriteOutcome::committed);

  fixture.names->follow(tenants({{"other", 10}}));
  ASSERT_TRUE(fixture.until([&] { return !fixture.names->states().contains("acme"); }));
  EXPECT_EQ(fixture.lookup("acme", "/a").outcome, LookupOutcome::unavailable);
  EXPECT_EQ(fixture.put("acme", "/b", entry).outcome, WriteOutcome::unavailable);
  EXPECT_EQ(fixture.remove("acme", "/a").outcome, WriteOutcome::unavailable);
  EXPECT_FALSE(fixture.list("acme", "/").finished);

  // Back again: a space opens once on a node, and what it held is still there.
  fixture.names->follow(tenants({{"acme", 10}, {"other", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  EXPECT_EQ(fixture.state("acme").entries, 1u);
  EXPECT_EQ(fixture.lookup("acme", "/a").outcome, LookupOutcome::found);
}

TEST(NamesNamespace, OpensEveryTenantAFewAtATime) {
  NamespaceOptions options;
  options.opening_max = 2;
  Fixture fixture(1, options);
  std::vector<std::pair<std::string, uint64_t>> many;
  for (int i = 0; i < 7; ++i) many.emplace_back("t" + std::to_string(i), 10);
  fixture.names->follow(tenants(many));
  size_t most = 0;
  ASSERT_TRUE(fixture.until([&] {
    size_t opening = 0;
    size_t serving = 0;
    for (const auto& [id, state] : fixture.names->states()) {
      if (state.phase == SpacePhase::opening || state.phase == SpacePhase::counting) ++opening;
      if (state.phase == SpacePhase::serving) ++serving;
    }
    most = std::max(most, opening);
    return serving == many.size();
  }));
  EXPECT_LE(most, 2u);
}

// An open that outlives its deadline may yet land, and a space opens once on a node, so every later
// open is refused: the space is served all the same.
TEST(NamesNamespace, ServesASpaceThatIsOpenAlready) {
  Fixture fixture;
  (void)fixture.open(0, "acme");
  fixture.names->follow(tenants({{"acme", 10}}));
  EXPECT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
}

TEST(NamesNamespace, RetriesAFailureOnTheInjectedTimeWhileOthersServe) {
  // The space opened on a peer with options other than the defaults and written: this node's open
  // is refused, every time.
  Fixture fixture(2);
  auto other = Context::Registers::defaults();
  other.form.stamp = dagda::heads::StampKind::lamport;
  const auto opened = call<dagda::SpaceOpened>(
      fixture.world, [&](auto executor, auto done) { fixture.stores.api(1).registers().open("aonbharr.paths.acme", other, deadline, executor, done); });
  ASSERT_TRUE(opened && opened->opened);
  fixture.commit(1, opened->space, {RegisterOp::put("/a", bytes("a"))});

  fixture.names->follow(tenants({{"acme", 10}, {"other", 10}}));
  ASSERT_TRUE(fixture.until([&] { return fixture.state("acme").phase == SpacePhase::retrying; })) << fixture.describe("acme");
  EXPECT_TRUE(fixture.serves("other")) << fixture.describe("other");
  EXPECT_EQ(fixture.state("acme").failures, 1u);
  EXPECT_FALSE(fixture.state("acme").why.empty());
  EXPECT_EQ(fixture.lookup("acme", "/a").outcome, LookupOutcome::unavailable);

  fixture.run_for(std::chrono::milliseconds(300));
  EXPECT_EQ(fixture.state("acme").failures, 1u);
  fixture.time.advance(std::chrono::seconds(1));
  EXPECT_TRUE(fixture.until([&] { return fixture.state("acme").failures == 2; })) << fixture.describe("acme");
}

TEST(NamesNamespace, AnswersEveryCallOnceAfterStop) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto entry = fixture.entry("hello");
  ASSERT_EQ(fixture.put("acme", "/a", entry).outcome, WriteOutcome::committed);

  // One in flight when it stops, the rest after.
  int answered = 0;
  const auto executor = fixture.world.io.get_executor();
  fixture.names->put("acme", "/b", entry, executor, [&](PathWrite) { ++answered; });
  fixture.names->stop();
  fixture.names->lookup("acme", "/a", executor, [&](Lookup got) {
    ++answered;
    EXPECT_EQ(got.outcome, LookupOutcome::unavailable);
  });
  fixture.names->put("acme", "/c", entry, executor, [&](PathWrite got) {
    ++answered;
    EXPECT_EQ(got.outcome, WriteOutcome::unavailable);
  });
  fixture.names->list("acme", "/", {}, executor, [&](Listing got) {
    ++answered;
    EXPECT_FALSE(got.finished);
  });
  EXPECT_EQ(answered, 0) << "a completion was called inline";
  ASSERT_TRUE(fixture.until([&] { return answered == 4; }));
  fixture.run_for(std::chrono::milliseconds(300));
  EXPECT_EQ(answered, 4);
  EXPECT_TRUE(fixture.names->states().empty());
}

}  // namespace
}  // namespace aonbharr::names
