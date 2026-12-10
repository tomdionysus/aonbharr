//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// TODO/2026-12-07-namespace-and-entries.md, "Operating": the readiness check `aonbharr.paths` is not
// ready until every tenant followed can be read here, and from then on a tenant that cannot be read
// is degraded, never not ready. Readable is what counts: a space still being counted, or one whose
// work is being retried, serves its lookups.

#include <gtest/gtest.h>

#include <map>
#include <string>

#include "aonbharr/names/paths_health.h"

namespace aonbharr::names {
namespace {

using dannan::status::Health;
using States = std::map<std::string, SpaceState>;

const SpaceState waiting{};
const SpaceState counting{SpacePhase::counting, true, false, 0, 0, ""};
const SpaceState serving{SpacePhase::serving, true, true, 4, 0, ""};
const SpaceState refused{SpacePhase::retrying, false, false, 0, 2, "opening it: refused"};
const SpaceState behind{SpacePhase::retrying, true, true, 4, 1, "reading its head: no answer"};

TEST(NamesPathsHealth, IsNotReadyUntilEveryTenantCanBeRead) {
  PathsHealth health;
  const auto none = health.judge(States{{"acme", waiting}, {"other", waiting}});
  EXPECT_EQ(none.health, Health::not_ready);
  EXPECT_NE(none.reason.find("2 of 2"), std::string::npos) << none.reason;
  const auto one = health.judge(States{{"acme", serving}, {"other", refused}});
  EXPECT_EQ(one.health, Health::not_ready);
  EXPECT_NE(one.reason.find("1 of 2"), std::string::npos) << one.reason;
  EXPECT_NE(one.reason.find("other"), std::string::npos) << one.reason;
  EXPECT_NE(one.reason.find(refused.why), std::string::npos) << one.reason;
  EXPECT_EQ(health.judge(States{{"acme", serving}, {"other", counting}}), (PathsVerdict{Health::ready, ""}));
}

TEST(NamesPathsHealth, IsReadyWithNoTenants) {
  PathsHealth health;
  EXPECT_EQ(health.judge(States{}), (PathsVerdict{Health::ready, ""}));
}

TEST(NamesPathsHealth, ATenantThatCannotBeReadLaterOnlyDegrades) {
  PathsHealth health;
  ASSERT_EQ(health.judge(States{{"acme", serving}}).health, Health::ready);
  const auto added = health.judge(States{{"acme", serving}, {"new", waiting}});
  EXPECT_EQ(added.health, Health::degraded);
  EXPECT_NE(added.reason.find("new"), std::string::npos) << added.reason;
  // Not even when none can be read.
  EXPECT_EQ(health.judge(States{{"new", refused}}).health, Health::degraded);
  EXPECT_EQ(health.judge(States{{"acme", serving}, {"new", serving}}), (PathsVerdict{Health::ready, ""}));
}

TEST(NamesPathsHealth, ASpaceBehindButReadableIsReady) {
  PathsHealth health;
  EXPECT_EQ(health.judge(States{{"acme", behind}}), (PathsVerdict{Health::ready, ""}));
}

}  // namespace
}  // namespace aonbharr::names
