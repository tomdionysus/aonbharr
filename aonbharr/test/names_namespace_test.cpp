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
#include "aonbharr/test/fixtures/paths_cluster.h"
#include "dagda/context.h"
#include "dagda/test/fixtures/sim_nodes.h"
#include "dannan/status/log.h"
#include "dannan/test/fixtures/stepped_time.h"

namespace aonbharr::names {
namespace {

using namespace aonbharr::names::test;
using Fixture = PathsCluster;

TEST(NamesNamespace, NamesATenantsSpace) { EXPECT_EQ(paths_space("acme"), "aonbharr.paths.acme"); }

TEST(NamesNamespace, ReadsAnEntryOnlyWhenTheRegisterNamesExactlyItsObjects) {
  Entry entry;
  entry.content.id.assign(32, 0x11);
  entry.content.length = 3;
  entry.media_type = "text/plain";
  entry.principal = "tester";
  entry.upload.fill(0x66);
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

TEST(NamesNamespace, APutSaysWhetherItReplacedWhatThePathHeld) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  EXPECT_FALSE(fixture.put("acme", "/a", fixture.entry("one")).replaced);
  EXPECT_TRUE(fixture.put("acme", "/a", fixture.entry("two")).replaced);
  ASSERT_EQ(fixture.remove("acme", "/a").outcome, WriteOutcome::committed);
  EXPECT_FALSE(fixture.put("acme", "/a", fixture.entry("three")).replaced) << "a tombstone is not a value";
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

// "A single-page app", "The fallback".
TEST(NamesNamespace, FallsBackOnlyWhereNothingElseAnswers) {
  Fixture fixture;
  auto followed = std::make_shared<Tenants>(*tenants({{"acme", 10}}));
  auto& record = followed->records.at("acme");
  record.fallback = "/app.html";
  record.fallback_except = {"/assets/"};
  fixture.names->follow(followed);
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");

  // The file it names is not there yet: the path is what is absent.
  const auto before = fixture.lookup("acme", "/users/7");
  EXPECT_EQ(before.outcome, LookupOutcome::absent);
  EXPECT_EQ(before.key, "/users/7");

  const auto app = fixture.entry("the app");
  const auto index = fixture.entry("the index");
  ASSERT_EQ(fixture.put("acme", "/app.html", app).outcome, WriteOutcome::committed);
  ASSERT_EQ(fixture.put("acme", "/docs/index.html", index).outcome, WriteOutcome::committed);
  for (const std::string path : {"/users/7", "/users/j.smith", "/", "/other/"}) {
    const auto found = fixture.lookup("acme", path);
    ASSERT_EQ(found.outcome, LookupOutcome::found) << path << ": " << found.why;
    EXPECT_EQ(found.key, "/app.html") << path;
    EXPECT_EQ(found.entry, std::optional<Entry>(app)) << path;
  }
  EXPECT_EQ(fixture.lookup("acme", "/assets/gone.js").outcome, LookupOutcome::absent);
  EXPECT_EQ(fixture.lookup("acme", "/docs").outcome, LookupOutcome::redirect);
  EXPECT_EQ(fixture.lookup("acme", "/docs/").entry, std::optional<Entry>(index));

  // A record that changes is followed, the space already open.
  auto changed = std::make_shared<Tenants>(*followed);
  changed->records.at("acme").fallback.clear();
  changed->records.at("acme").fallback_except.clear();
  fixture.names->follow(changed);
  EXPECT_TRUE(fixture.until([&] { return fixture.lookup("acme", "/users/7").outcome == LookupOutcome::absent; }));
}

// "No fallback is taken for a register that cannot be read": it would hide a fault behind a page.
TEST(NamesNamespace, HidesNoFaultBehindTheFallback) {
  Fixture fixture(3);
  const auto space = fixture.open_on_peers("acme");
  fixture.commit(1, space, {RegisterOp::put("/garbage", bytes("garbage")), RegisterOp::put("/bad/index.html", bytes("garbage"))});
  auto followed = std::make_shared<Tenants>(*tenants({{"acme", 10}}));
  followed->records.at("acme").fallback = "/app.html";
  fixture.names->follow(followed);
  ASSERT_TRUE(fixture.counts("acme", 2)) << fixture.describe("acme");
  ASSERT_EQ(fixture.put("acme", "/app.html", fixture.entry("the app")).outcome, WriteOutcome::committed);
  EXPECT_EQ(fixture.lookup("acme", "/garbage").outcome, LookupOutcome::refused);
  EXPECT_EQ(fixture.lookup("acme", "/bad/").outcome, LookupOutcome::refused);

  fixture.names->stop();
  EXPECT_EQ(fixture.lookup("acme", "/users/7").outcome, LookupOutcome::unavailable);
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
  Fixture fixture(3, options);
  const auto space = fixture.open_on_peers("acme");
  const auto entry = fixture.entry("shared", 1);
  std::vector<RegisterOp> ops;
  for (int i = 0; i < 5; ++i) ops.push_back(put_op("/" + std::to_string(i), entry));
  fixture.commit(1, space, std::move(ops));
  fixture.commit(1, space, {RegisterOp::remove("/4")});

  fixture.names->follow(tenants({{"acme", 10}}));
  EXPECT_TRUE(fixture.counts("acme", 4)) << fixture.describe("acme");
}

TEST(NamesNamespace, RefusesARegisterThatIsNotAnEntry) {
  Fixture fixture(3);
  const auto space = fixture.open_on_peers("acme");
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
    fixture.names->put("acme", path, entry, std::nullopt, fixture.world.io.get_executor(), [&](PathWrite answer) { answers.push_back(std::move(answer)); });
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

// An entry never names bytes the cluster does not hold: Dagda refuses a register whose reference no
// node can show, and the path stays as it was.
TEST(NamesNamespace, AnEntryWhoseObjectNoNodeHoldsIsNotCommitted) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 2}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto held = fixture.entry("hello");
  ASSERT_EQ(fixture.put("acme", "/a", held).outcome, WriteOutcome::committed);
  ASSERT_TRUE(fixture.counts("acme", 1)) << fixture.describe("acme");

  auto missing = held;
  missing.content.id.assign(held.content.id.size(), 0x5a);
  for (const std::string path : {"/a", "/b"}) {
    SCOPED_TRACE(path);
    const auto refused = fixture.put("acme", path, missing);
    EXPECT_NE(refused.outcome, WriteOutcome::committed);
    EXPECT_FALSE(refused.replaced);
    EXPECT_FALSE(refused.why.empty());
  }
  const auto kept = fixture.lookup("acme", "/a");
  ASSERT_TRUE(kept.entry) << kept.why;
  EXPECT_EQ(kept.entry->content.id, held.content.id);
  EXPECT_EQ(fixture.lookup("acme", "/b").outcome, LookupOutcome::absent);

  // The place the refused path took is given back: the tenant's last one is still free.
  EXPECT_EQ(fixture.put("acme", "/c", held).outcome, WriteOutcome::committed);
}

// "Writes": a put made again after a commit that did not finish is held to what the first was
// conditioned on. Whether the first landed is told by the upload's id, never by equal content. Its own
// record is written again, as it may stand on this node alone.
TEST(NamesNamespace, APutMadeAgainFindsItsOwnRecordAndConfirmsIt) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 1}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto entry = fixture.entry("hello");
  const auto first = fixture.put("acme", "/a", entry);
  ASSERT_EQ(first.outcome, WriteOutcome::committed) << first.why;
  ASSERT_TRUE(first.base);
  EXPECT_FALSE(first.base->version);
  EXPECT_FALSE(first.base->live);

  // The first took the tenant's last place, and the second is not refused for it.
  const auto again = fixture.put("acme", "/a", entry, first.base);
  ASSERT_EQ(again.outcome, WriteOutcome::committed) << again.why;
  EXPECT_FALSE(again.replaced);
  EXPECT_EQ(fixture.lookup("acme", "/a").version, again.version);
  EXPECT_EQ(fixture.lookup("acme", "/a").entry, std::optional<Entry>(entry));
  EXPECT_TRUE(fixture.counts("acme", 1)) << "counted twice: " << fixture.describe("acme");

  const auto next = fixture.entry("hello");
  const auto over = fixture.put("acme", "/a", next);
  ASSERT_EQ(over.outcome, WriteOutcome::committed) << over.why;
  ASSERT_TRUE(over.base);
  EXPECT_EQ(over.base->version, std::optional(again.version));
  EXPECT_TRUE(over.base->live);
  const auto over_again = fixture.put("acme", "/a", next, over.base);
  ASSERT_EQ(over_again.outcome, WriteOutcome::committed) << over_again.why;
  EXPECT_EQ(fixture.lookup("acme", "/a").version, over_again.version);
  EXPECT_TRUE(over_again.replaced);
}

// The one rule: a write is acknowledged once a majority of the members hold it, and not by finding its
// own record on this node alone.
TEST(NamesNamespace, APutCutOffFromItsPeersIsNotCommittedUntilAMajorityHoldsIt) {
  Fixture fixture(3, {}, long_counted);
  const auto space = fixture.open(1, "acme");
  fixture.names->follow(tenants({{"acme", 1}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto entry = fixture.entry("hello");

  fixture.nodes.network().partition({{0}, {1, 2}});
  const auto first = fixture.put("acme", "/a", entry);
  EXPECT_EQ(first.outcome, WriteOutcome::unfinished);
  EXPECT_FALSE(first.why.empty());
  ASSERT_TRUE(first.base);
  EXPECT_FALSE(first.base->live);
  ASSERT_EQ(fixture.lookup("acme", "/a").entry, std::optional<Entry>(entry)) << "it does not stand here, so what follows proves nothing";
  EXPECT_EQ(fixture.put("acme", "/a", entry, first.base).outcome, WriteOutcome::unfinished) << "its own record, here alone";
  EXPECT_TRUE(fixture.holds(1, space, "/a", std::nullopt));

  fixture.nodes.network().heal();
  PathWrite again;
  ASSERT_TRUE(fixture.until([&] {
    again = fixture.put("acme", "/a", entry, first.base);
    return again.outcome != WriteOutcome::unfinished;
  }));
  ASSERT_EQ(again.outcome, WriteOutcome::committed) << again.why;
  EXPECT_FALSE(again.replaced) << "the path held nothing before this upload";
  EXPECT_TRUE(fixture.until([&] { return fixture.holds(1, space, "/a", entry); }));
  EXPECT_TRUE(fixture.counts("acme", 1)) << fixture.describe("acme");
}

TEST(NamesNamespace, ARemoveCutOffFromItsPeersIsNotCommittedHoweverOftenItIsAsked) {
  Fixture fixture(3, {}, long_counted);
  const auto space = fixture.open(1, "acme");
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto entry = fixture.entry("hello");
  ASSERT_EQ(fixture.put("acme", "/a", entry).outcome, WriteOutcome::committed);
  ASSERT_TRUE(fixture.until([&] { return fixture.holds(1, space, "/a", entry); }));

  fixture.nodes.network().partition({{0}, {1, 2}});
  EXPECT_EQ(fixture.remove("acme", "/a").outcome, WriteOutcome::unfinished);
  EXPECT_EQ(fixture.remove("acme", "/a").outcome, WriteOutcome::unfinished) << "its own tombstone, here alone";
  EXPECT_TRUE(fixture.holds(1, space, "/a", entry));

  fixture.nodes.network().heal();
  ASSERT_TRUE(fixture.until([&] { return fixture.remove("acme", "/a").outcome == WriteOutcome::committed; }));
  EXPECT_TRUE(fixture.until([&] { return fixture.holds(1, space, "/a", std::nullopt); }));
}

// A cut that lasts makes no majority of the member it left alone: the others may have gone on without it.
TEST(NamesNamespace, AMemberThatNoLongerSeesItsPeersStillCommitsNothing) {
  Fixture fixture(3);
  const auto space = fixture.open(1, "acme");
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto held = fixture.entry("held");
  ASSERT_EQ(fixture.put("acme", "/held", held).outcome, WriteOutcome::committed);
  ASSERT_TRUE(fixture.until([&] { return fixture.holds(1, space, "/held", held); }));

  fixture.nodes.network().partition({{0}, {1, 2}});
  ASSERT_TRUE(fixture.comes_to_see_no_peer(0));
  EXPECT_NE(fixture.put("acme", "/a", fixture.entry("hello")).outcome, WriteOutcome::committed);
  EXPECT_NE(fixture.remove("acme", "/held").outcome, WriteOutcome::committed);
  EXPECT_TRUE(fixture.holds(1, space, "/a", std::nullopt));
  EXPECT_TRUE(fixture.holds(1, space, "/held", held));
}

// One member away is no reason to refuse a write: two of three are a majority.
TEST(NamesNamespace, AWriteIsCommittedWithOneOfThreeMembersAway) {
  Fixture fixture(3);
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto entry = fixture.entry("hello");
  fixture.nodes.network().partition({{0, 1}, {2}});
  const auto made = fixture.put("acme", "/a", entry);
  EXPECT_EQ(made.outcome, WriteOutcome::committed) << made.why;
  const auto gone = fixture.remove("acme", "/a");
  EXPECT_EQ(gone.outcome, WriteOutcome::committed) << gone.why;
}

// Any member may be left alone, and may restart so: it reads what it holds, and still acknowledges no write.
TEST(NamesNamespace, AMemberRestartedAloneReadsWhatItHoldsAndCommitsNothing) {
  Fixture fixture(3);
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto entry = fixture.entry("hello");
  ASSERT_EQ(fixture.put("acme", "/a", entry).outcome, WriteOutcome::committed);
  ASSERT_TRUE(fixture.stores.api(0).objects().has(id_of(entry.content)));

  fixture.nodes.network().partition({{0}, {1, 2}});
  fixture.restart_first();
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.until([&] { return fixture.state("acme").readable; })) << fixture.describe("acme");
  EXPECT_EQ(fixture.lookup("acme", "/a").entry, std::optional<Entry>(entry));
  const auto read = call<dagda::store::ReadResult>(
      fixture.world, [&](auto executor, auto done) { fixture.stores.api(0).objects().read(id_of(entry.content), {}, deadline, executor, done); });
  ASSERT_TRUE(read && read->object) << "the bytes it holds were not read";
  EXPECT_EQ(read->object->bytes, bytes("hello"));
  ASSERT_TRUE(fixture.comes_to_see_no_peer(0));
  EXPECT_NE(fixture.put("acme", "/b", entry).outcome, WriteOutcome::committed);
}

TEST(NamesNamespace, APutMadeAgainDoesNotUndoAnothersWriteOfEqualContent) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto entry = fixture.entry("hello");
  const auto first = fixture.put("acme", "/a", entry);
  ASSERT_EQ(first.outcome, WriteOutcome::committed) << first.why;
  const auto others = fixture.entry("hello");
  const auto between = fixture.put("acme", "/a", others);
  ASSERT_EQ(between.outcome, WriteOutcome::committed) << between.why;

  const auto again = fixture.put("acme", "/a", entry, first.base);
  EXPECT_EQ(again.outcome, WriteOutcome::unavailable);
  EXPECT_FALSE(again.why.empty());
  const auto kept = fixture.lookup("acme", "/a");
  EXPECT_EQ(kept.version, between.version);
  EXPECT_EQ(kept.entry, std::optional<Entry>(others));
}

TEST(NamesNamespace, APutMadeAgainDoesNotUndoADelete) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  ASSERT_EQ(fixture.put("acme", "/there", fixture.entry("before")).outcome, WriteOutcome::committed);
  for (const std::string path : {"/there", "/new"}) {
    SCOPED_TRACE(path);
    const auto entry = fixture.entry("hello");
    const auto first = fixture.put("acme", path, entry);
    ASSERT_EQ(first.outcome, WriteOutcome::committed) << first.why;
    ASSERT_EQ(fixture.remove("acme", path).outcome, WriteOutcome::committed);
    EXPECT_EQ(fixture.put("acme", path, entry, first.base).outcome, WriteOutcome::unavailable);
    EXPECT_EQ(fixture.lookup("acme", path).outcome, LookupOutcome::absent);
  }
}

TEST(NamesNamespace, APutMadeAgainIsMadeWhereItsPathIsAsItWas) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto entry = fixture.entry("hello");
  const auto fresh = fixture.put("acme", "/a", entry, PathBase{});
  ASSERT_EQ(fresh.outcome, WriteOutcome::committed) << fresh.why;
  EXPECT_FALSE(fresh.replaced);
  const auto next = fixture.entry("next");
  const auto over = fixture.put("acme", "/a", next, PathBase{fresh.version, true});
  ASSERT_EQ(over.outcome, WriteOutcome::committed) << over.why;
  EXPECT_TRUE(over.replaced);
  EXPECT_EQ(fixture.lookup("acme", "/a").entry, std::optional<Entry>(next));
}

// What a put answers is what its commit did, not what its read found.
TEST(NamesNamespace, ADeleteBetweenAPutsReadAndItsCommitIsSeen) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  ASSERT_EQ(fixture.put("acme", "/a", fixture.entry("before")).outcome, WriteOutcome::committed);
  const auto space = fixture.space_of("acme");
  const auto entry = fixture.entry("hello");
  Fixture::Queued removed;
  fixture.clock.tell([&](std::size_t reading) {
    if (reading == commit_reading) removed = fixture.queue(space, {RegisterOp::remove("/a")});
  });
  const auto made = fixture.put("acme", "/a", entry);
  fixture.clock.tell({});
  ASSERT_TRUE(removed);
  ASSERT_TRUE(fixture.was_made(removed));
  ASSERT_EQ(made.outcome, WriteOutcome::committed) << made.why;
  EXPECT_FALSE(made.replaced) << "the path held nothing when it was written";
  ASSERT_TRUE(made.base);
  EXPECT_FALSE(made.base->live);
  EXPECT_EQ(fixture.lookup("acme", "/a").entry, std::optional<Entry>(entry));
}

// A plain put asks no condition, so it is never refused for another's write: the later write wins (the
// cluster design, 3.4, a merged write always succeeds locally).
TEST(NamesNamespace, APlainPutIsMadeHoweverOftenOthersWriteItsPath) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto space = fixture.space_of("acme");
  std::vector<Entry> others;
  for (int i = 0; i < 5; ++i) others.push_back(fixture.entry("another"));
  const auto entry = fixture.entry("hello");
  std::vector<Fixture::Queued> queued;
  fixture.clock.tell([&](std::size_t reading) {
    if (reading >= commit_reading && queued.size() < others.size()) queued.push_back(fixture.queue(space, {put_op("/a", others[queued.size()])}));
  });
  const auto made = fixture.put("acme", "/a", entry);
  fixture.clock.tell({});
  ASSERT_EQ(made.outcome, WriteOutcome::committed) << made.why;
  EXPECT_TRUE(made.replaced);
  ASSERT_GE(queued.size(), 2u) << "others wrote at too few of its tries to prove anything";
  for (const auto& other : queued) EXPECT_TRUE(fixture.was_made(other));
  const auto found = fixture.lookup("acme", "/a");
  EXPECT_EQ(found.entry, std::optional<Entry>(entry));
  EXPECT_EQ(found.version, made.version);
}

TEST(NamesNamespace, ThrowsForAnEntryThatCannotBeStored) {
  Fixture fixture;
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  const auto ignore = [](PathWrite) { FAIL() << "a refused put answered"; };
  auto entry = fixture.entry("hello");
  entry.media_type = "";
  EXPECT_THROW(fixture.names->put("acme", "/a", entry, std::nullopt, fixture.world.io.get_executor(), ignore), BadEntry);
  entry = fixture.entry("hello");
  entry.content.id.assign(48, 0x11);
  EXPECT_THROW(fixture.names->put("acme", "/a", entry, std::nullopt, fixture.world.io.get_executor(), ignore), BadEntry);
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

// The note's "Operating": readiness is told, never polled for.
TEST(NamesNamespace, TellsItsObserverOfEachFollowAndEachChange) {
  Fixture fixture;
  fixture.run_for(std::chrono::milliseconds(300));
  EXPECT_TRUE(fixture.told.empty()) << "told before any tenants were known";

  // No tenants at all is something to tell: the node has no path it cannot read.
  fixture.names->follow(tenants({}));
  ASSERT_TRUE(fixture.until([&] { return !fixture.told.empty(); }));
  EXPECT_TRUE(fixture.told.back().empty());

  // First as not readable, last as the state in force.
  const auto before = fixture.told.size();
  fixture.names->follow(tenants({{"acme", 10}}));
  ASSERT_TRUE(fixture.serves("acme")) << fixture.describe("acme");
  ASSERT_GT(fixture.told.size(), before);
  ASSERT_TRUE(fixture.told[before].contains("acme"));
  EXPECT_FALSE(fixture.told[before].at("acme").readable);
  EXPECT_EQ(fixture.told.back(), fixture.names->states());

  // A tenant gone is told of too.
  fixture.names->follow(tenants({}));
  ASSERT_TRUE(fixture.until([&] { return fixture.told.back().empty(); }));

  fixture.names->stop();
  const auto last = fixture.told.size();
  fixture.names->follow(tenants({{"acme", 10}}));
  fixture.run_for(std::chrono::milliseconds(300));
  EXPECT_EQ(fixture.told.size(), last) << "told after it was stopped";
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
  fixture.names->put("acme", "/b", entry, std::nullopt, executor, [&](PathWrite) { ++answered; });
  fixture.names->stop();
  fixture.names->lookup("acme", "/a", executor, [&](Lookup got) {
    ++answered;
    EXPECT_EQ(got.outcome, LookupOutcome::unavailable);
  });
  fixture.names->put("acme", "/c", entry, std::nullopt, executor, [&](PathWrite got) {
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
