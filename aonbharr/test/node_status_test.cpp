//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// TODO/2026-12-07-namespace-and-entries.md, "Operating", "Status": what the tenants, their paths and
// the uploads publish on the node's surface. A host two tenants claim is named with both ("Spaces").
// Law 4: no key is made from a tenant, and no value grows with how many there are.

#include <gtest/gtest.h>

#include <cstdint>
#include <map>
#include <string>
#include <variant>

#include "aonbharr/node/status.h"

namespace aonbharr::node {
namespace {

using dannan::status::Surface;
using names::LoaderPhase;
using names::LoaderState;
using names::SpacePhase;
using names::SpaceState;
using names::Tenant;
using names::Tenants;

// The value under `key`; a failure and a default when there is none of that type.
template <class T>
T value(const Surface& surface, const std::string& key) {
  const auto snapshot = surface.snapshot();
  const auto found = snapshot.values.find(key);
  if (found == snapshot.values.end() || !std::holds_alternative<T>(found->second)) {
    ADD_FAILURE() << key << " is not published, or is of another type";
    return T{};
  }
  return std::get<T>(found->second);
}

std::uint64_t number(const Surface& surface, const std::string& key) { return value<std::uint64_t>(surface, key); }
std::string text(const Surface& surface, const std::string& key) { return value<std::string>(surface, key); }

bool names(const std::string& in, const std::string& what) { return in.find(what) != std::string::npos; }

Tenants loaded(const std::map<std::string, Tenant>& records) {
  Tenants out;
  out.at.generation = 7;
  out.records = records;
  out.hosts = names::HostTable(records);
  return out;
}

Tenant with_host(const std::string& host) {
  Tenant out;
  out.hosts = {host};
  return out;
}

TEST(NodeStatus, SaysWhereTheLoaderIsBeforeAnythingIsLoaded) {
  Surface surface;
  publish_tenants(surface, LoaderState{LoaderPhase::retrying, 3, "opening the space: refused"}, nullptr);
  EXPECT_EQ(text(surface, "aonbharr.tenants.phase"), "retrying");
  EXPECT_EQ(number(surface, "aonbharr.tenants.failures"), 3u);
  EXPECT_EQ(text(surface, "aonbharr.tenants.why"), "opening the space: refused");
  // Nothing is loaded, which is not the same as none.
  EXPECT_EQ(surface.snapshot().values.count("aonbharr.tenants.loaded"), 0u);
}

TEST(NodeStatus, NamesTheTenantsRefusedAndBothTenantsOfAHostInConflict) {
  Surface surface;
  auto tenants = loaded({{"acme", with_host("www.example.com")}, {"other", with_host("www.example.com")}, {"third", with_host("third.example.com")}});
  tenants.refused = {{"BAD", "not a tenant id"}};
  publish_tenants(surface, LoaderState{LoaderPhase::loaded, 0, ""}, &tenants);
  EXPECT_EQ(text(surface, "aonbharr.tenants.phase"), "loaded");
  EXPECT_EQ(text(surface, "aonbharr.tenants.why"), "");
  EXPECT_EQ(number(surface, "aonbharr.tenants.generation"), 7u);
  EXPECT_EQ(number(surface, "aonbharr.tenants.loaded"), 3u);
  EXPECT_EQ(number(surface, "aonbharr.tenants.refused"), 1u);
  EXPECT_EQ(number(surface, "aonbharr.tenants.conflicts"), 1u);
  const auto refused = text(surface, "aonbharr.tenants.refused_first");
  EXPECT_TRUE(names(refused, "BAD") && names(refused, "not a tenant id")) << refused;
  const auto conflict = text(surface, "aonbharr.tenants.conflicts_first");
  EXPECT_TRUE(names(conflict, "www.example.com") && names(conflict, "acme") && names(conflict, "other")) << conflict;
  EXPECT_FALSE(names(conflict, "third")) << conflict;
}

// The namespace note, "Two records for one tenant": the operator is told which tenants to settle.
TEST(NodeStatus, NamesTheTenantsThatHoldMoreThanOneRecord) {
  Surface surface;
  auto tenants = loaded({{"acme", with_host("acme.example.com")}, {"other", with_host("other.example.com")}});
  publish_tenants(surface, LoaderState{LoaderPhase::loaded, 0, ""}, &tenants);
  EXPECT_EQ(number(surface, "aonbharr.tenants.unsettled"), 0u);
  EXPECT_EQ(text(surface, "aonbharr.tenants.unsettled_first"), "");
  tenants.unsettled = {{"acme", 2}};
  publish_tenants(surface, LoaderState{LoaderPhase::loaded, 0, ""}, &tenants);
  EXPECT_EQ(number(surface, "aonbharr.tenants.unsettled"), 1u);
  EXPECT_EQ(text(surface, "aonbharr.tenants.unsettled_first"), "acme: 2 records");
}

TEST(NodeStatus, AConflictPutRightIsNoLongerNamed) {
  Surface surface;
  const auto in_conflict = loaded({{"acme", with_host("www.example.com")}, {"other", with_host("www.example.com")}});
  publish_tenants(surface, LoaderState{LoaderPhase::loaded, 0, ""}, &in_conflict);
  const auto right = loaded({{"acme", with_host("www.example.com")}});
  publish_tenants(surface, LoaderState{LoaderPhase::loaded, 0, ""}, &right);
  EXPECT_EQ(number(surface, "aonbharr.tenants.conflicts"), 0u);
  EXPECT_EQ(text(surface, "aonbharr.tenants.conflicts_first"), "");
}

TEST(NodeStatus, CountsThePathsOverEveryTenantAndNamesTheFirstThatCannotBeRead) {
  Surface surface;
  publish_paths(surface, {{"acme", SpaceState{SpacePhase::serving, true, true, 4, 0, ""}},
                          {"counted", SpaceState{SpacePhase::counting, true, false, 0, 0, ""}},
                          {"shut", SpaceState{SpacePhase::retrying, false, false, 0, 2, "opening it: refused"}},
                          {"zoo", SpaceState{SpacePhase::retrying, true, true, 5, 1, "reading its head: no answer"}}});
  EXPECT_EQ(number(surface, "aonbharr.paths.tenants"), 4u);
  EXPECT_EQ(number(surface, "aonbharr.paths.readable"), 3u);
  EXPECT_EQ(number(surface, "aonbharr.paths.writable"), 2u);
  EXPECT_EQ(number(surface, "aonbharr.paths.retrying"), 2u);
  EXPECT_EQ(number(surface, "aonbharr.paths.entries"), 9u);
  const auto first = text(surface, "aonbharr.paths.unreadable_first");
  EXPECT_TRUE(names(first, "shut") && names(first, "opening it: refused")) << first;
  EXPECT_FALSE(names(first, "zoo")) << first;

  publish_paths(surface, {{"acme", SpaceState{SpacePhase::serving, true, true, 4, 0, ""}}});
  EXPECT_EQ(text(surface, "aonbharr.paths.unreadable_first"), "");
}

TEST(NodeStatus, SaysWhetherUploadsAreTakenAndWhyNot) {
  Surface surface;
  publish_uploads(surface, serve::Spool::Emptied{serve::SpoolEnd::failed, 0, "the directory is not a spool's"});
  EXPECT_FALSE(value<bool>(surface, "aonbharr.uploads.taken"));
  EXPECT_EQ(text(surface, "aonbharr.uploads.why"), "the directory is not a spool's");
  publish_uploads(surface, serve::Spool::Emptied{serve::SpoolEnd::done, 2, ""});
  EXPECT_TRUE(value<bool>(surface, "aonbharr.uploads.taken"));
  EXPECT_EQ(text(surface, "aonbharr.uploads.why"), "");
}

TEST(NodeStatus, StaysBoundedWhateverTheTenants) {
  Surface surface;
  std::map<std::string, Tenant> records;
  std::map<std::string, SpaceState> states;
  for (int i = 0; i < 500; ++i) {
    const auto id = "tenant-" + std::to_string(i);
    records[id] = with_host("www.example.com");
    states[id] = SpaceState{SpacePhase::retrying, false, false, 0, 1, std::string(100000, 'x')};
  }
  auto tenants = loaded(records);
  for (int i = 0; i < 500; ++i) tenants.refused.push_back({std::string(1000, 'K') + "\n\xff", std::string(1000, 'w')});
  publish_tenants(surface, LoaderState{LoaderPhase::retrying, 1, std::string(100000, 'y')}, &tenants);
  publish_paths(surface, states);
  const auto snapshot = surface.snapshot();
  ASSERT_FALSE(snapshot.values.empty());
  EXPECT_LE(snapshot.values.size(), 20u);
  for (const auto& [key, held] : snapshot.values) {
    if (!std::holds_alternative<std::string>(held)) continue;
    const auto& said = std::get<std::string>(held);
    EXPECT_LE(said.size(), status_text_max) << key;
    // A refused key is whatever bytes the space held.
    for (const char c : said) ASSERT_TRUE(c >= 0x20 && c < 0x7f) << key;
  }
  // The number left unnamed is told.
  EXPECT_TRUE(names(text(surface, "aonbharr.tenants.refused_first"), "and 496 more"));
}

}  // namespace
}  // namespace aonbharr::node
