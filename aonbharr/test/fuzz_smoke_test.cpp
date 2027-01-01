//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// Every parser of untrusted bytes has a fuzz target (CLAUDE.md, "Style"), run on each gate through
// Dannan's smoke: its seeds, then mutations of them, then noise. A finding is an exception out of
// the target (its own check failing, or anything the parser does not document); the libFuzzer
// binaries go further.

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "dannan/fuzz/fuzz.h"

namespace aonbharr {
namespace {

TEST(FuzzSmoke, EveryTargetIsRegistered) {
  std::vector<std::string> names;
  for (const auto& target : dannan::fuzz::targets()) names.push_back(target.name);
  std::sort(names.begin(), names.end());
  EXPECT_EQ(names, (std::vector<std::string>{"administrator", "authorization", "cache_control", "claim_record", "digest", "entry", "host", "listing",
                                             "media_type", "path", "tenant", "tenant_change", "tenant_fields", "tenant_holding", "tenant_order"}));
}

TEST(FuzzSmoke, EveryTargetHoldsOverItsSeedsMutationsAndNoise) {
  for (const auto& target : dannan::fuzz::targets()) {
    SCOPED_TRACE(target.name);
    EXPECT_GT(dannan::fuzz::smoke(target), dannan::fuzz::SmokeOptions{}.mutations);
  }
}

}  // namespace
}  // namespace aonbharr
