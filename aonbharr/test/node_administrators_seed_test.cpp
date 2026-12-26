//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The cluster design, 3.8: the seed is written once and never read into the space again; an identity comes
// from the founding and the name, never the place in the seed; a run writes only identities with neither a
// record nor a withdrawal; what the old state held is judged once and written first. And Tom's ruling of
// 2026-12-26, "Removal stops it": a node's own setting lets in nothing its copy shows as removed.

#include <gtest/gtest.h>

#include <map>
#include <string>

#include "aonbharr/node/administrators_seed.h"
#include "dannan/crypto/openssl/adapters.h"

namespace aonbharr::node {
namespace {

using dannan::net::Bytes;
using Entries = std::map<std::string, Bytes>;

const std::string founding = "5f0d";

dannan::admin::Token token(const std::string& subject, uint8_t digit) {
  dannan::admin::Token out;
  out.subject = subject;
  out.digest = Bytes(32, digit);
  out.scopes = {"aonbharr:admin"};
  return out;
}

class NodeAdministratorsSeed : public ::testing::Test {
 protected:
  SeedStep next(EarlierAdministrators earlier = EarlierAdministrators::none) const { return next_seed_step(entries, seed, founding, earlier, hash); }

  // Every step held in turn, as the caller does it; the steps taken.
  size_t run() {
    size_t steps = 0;
    for (auto step = next(); !step.finished; step = next()) {
      EXPECT_FALSE(step.writes.empty()) << step.waits;
      if (step.writes.empty() || ++steps > 10) break;
      for (const auto& [key, value] : step.writes) EXPECT_TRUE(entries.emplace(key, value).second) << key << " written over";
    }
    return steps;
  }

  std::string key_of(const std::string& url) const { return issuer_key(seeded_issuer(founding, url, hash)); }

  const dannan::crypto::openssl::EvpHash hash{dannan::crypto::algorithm::sha3_256};
  AdministratorsSeed seed{{token("deploy", 1), token("backup", 2)}, {{"https://a.example", "a root"}, {"https://b.example", ""}}};
  Entries entries;
};

TEST_F(NodeAdministratorsSeed, WhatIsConfiguredIsWrittenBetweenTheTwoMarks) {
  auto step = next();
  ASSERT_EQ(step.writes.size(), 1u);
  EXPECT_TRUE(step.writes.contains(std::string(seed_judged_key)));
  entries.merge(step.writes);
  step = next();
  EXPECT_EQ(step.writes.size(), 4u);
  EXPECT_FALSE(step.writes.contains(std::string(seed_finished_key))) << "finished before its records are held";
  entries.merge(step.writes);
  step = next();
  ASSERT_EQ(step.writes.size(), 1u);
  EXPECT_TRUE(step.writes.contains(std::string(seed_finished_key)));
  entries.merge(step.writes);
  EXPECT_TRUE(next().finished);

  const auto held = administrators_of(entries);
  EXPECT_EQ(held.tokens.size(), 2u);
  EXPECT_EQ(held.issuers.size(), 2u);
  EXPECT_TRUE(held.refused.empty()) << "a mark is taken for a record";
}

TEST_F(NodeAdministratorsSeed, AFinishedSeedIsNeverBegunAgain) {
  run();
  seed.tokens.push_back(token("late", 3));
  const auto step = next();
  EXPECT_TRUE(step.finished);
  EXPECT_TRUE(step.writes.empty());
}

TEST_F(NodeAdministratorsSeed, ARunThatGoesOnPutsBackNothingTakenAwayOrChanged) {
  entries.merge(next().writes);
  const auto changed = encode(token("renamed", 1));
  const auto kept = token_key(Bytes(32, 1));
  const auto gone = token_key(Bytes(32, 2));
  entries[kept] = changed;
  entries[withdrawn_key(gone)] = encode_withdrawal();
  entries[withdrawn_key(key_of("https://a.example"))] = encode_withdrawal();
  run();
  EXPECT_EQ(entries.at(kept), changed);
  EXPECT_FALSE(entries.contains(gone));
  EXPECT_FALSE(entries.contains(key_of("https://a.example")));
  EXPECT_TRUE(entries.contains(key_of("https://b.example")));
}

TEST_F(NodeAdministratorsSeed, AnIssuersIdentityIsOfTheFoundingAndItsUrlNotItsPlace) {
  entries.merge(next().writes);
  entries[key_of("https://a.example")] = encode(seed.issuers[0]);
  // The file edited between the two runs: another issuer now stands first.
  seed.issuers = {{"https://c.example", ""}, {"https://b.example", ""}};
  run();
  EXPECT_EQ(decode_issuer(entries.at(key_of("https://a.example"))).url, "https://a.example");
  EXPECT_EQ(decode_issuer(entries.at(key_of("https://c.example"))).url, "https://c.example");
  EXPECT_NE(seeded_issuer("other", "https://a.example", hash), seeded_issuer(founding, "https://a.example", hash));
  EXPECT_THROW(seeded_issuer("", "https://a.example", hash), BadAdministrator);
}

TEST_F(NodeAdministratorsSeed, NothingIsSeededWhereTheOldStateHadAdministrators) {
  auto step = next(EarlierAdministrators::held);
  ASSERT_EQ(step.writes.size(), 1u);
  entries.merge(step.writes);
  // Judged once: what is said of the old state afterwards changes nothing.
  EXPECT_TRUE(next(EarlierAdministrators::none).finished);
  EXPECT_TRUE(administrators_of(entries).none());
}

TEST_F(NodeAdministratorsSeed, ACopyThatCannotBeReadWaitsAndASeedBegunGoesOn) {
  const auto step = next(EarlierAdministrators::not_known);
  EXPECT_FALSE(step.finished);
  EXPECT_TRUE(step.writes.empty());
  EXPECT_FALSE(step.waits.empty());

  entries.merge(next().writes);
  // Its own first records are not taken for the old state's.
  EXPECT_EQ(next(EarlierAdministrators::held).writes.size(), 4u);
  EXPECT_EQ(next(EarlierAdministrators::not_known).writes.size(), 4u);

  entries[std::string(seed_judged_key)] = Bytes{9, 9};
  EXPECT_TRUE(next().writes.empty());
  EXPECT_FALSE(next().finished);
  EXPECT_FALSE(next().waits.empty());
}

TEST_F(NodeAdministratorsSeed, ASeedThatCannotBeWrittenWholeWritesNothing) {
  seed.issuers.push_back({"http://plain.example", ""});
  EXPECT_THROW(next(), BadAdministrator);
}

TEST_F(NodeAdministratorsSeed, ASettingGrantsNoTokenThatWasRemoved) {
  run();
  const auto granted = [&] {
    std::vector<std::string> out;
    for (const auto& token : still_granted(seed, entries, founding, hash).tokens) out.push_back(token.subject);
    return out;
  };
  EXPECT_EQ(granted(), (std::vector<std::string>{"deploy", "backup"})) << "nothing is removed yet";
  entries[withdrawn_key(token_key(Bytes(32, 1)))] = encode_withdrawal();
  EXPECT_EQ(granted(), std::vector<std::string>{"backup"});
  // Its record may not have come here, and a withdrawal that cannot be read withdraws all the same.
  entries.erase(token_key(Bytes(32, 1)));
  entries[withdrawn_key(token_key(Bytes(32, 1)))] = Bytes{};
  EXPECT_EQ(granted(), std::vector<std::string>{"backup"});
  // A new token in the file is the way in, under the same name too.
  seed.tokens.push_back(token("deploy", 3));
  EXPECT_EQ(granted(), (std::vector<std::string>{"backup", "deploy"}));
}

TEST_F(NodeAdministratorsSeed, ASettingGrantsNoIssuerThatWasRemoved) {
  const auto granted = [&](const std::string& of) {
    std::vector<std::string> out;
    for (const auto& issuer : still_granted(seed, entries, of, hash).issuers) out.push_back(issuer.url);
    return out;
  };
  const std::vector<std::string> both{"https://a.example", "https://b.example"};
  const std::vector<std::string> second{"https://b.example"};
  EXPECT_EQ(granted(""), both) << "a node that waits has only its own setting";
  run();
  EXPECT_EQ(granted(founding), both);

  // A seeded one is known by its identity, though its record is not here or cannot be read.
  const auto seeded = key_of("https://a.example");
  entries[withdrawn_key(seeded)] = encode_withdrawal();
  EXPECT_EQ(granted(founding), second);
  entries[seeded] = Bytes{9};
  EXPECT_EQ(granted(founding), second);
  entries.erase(seeded);
  EXPECT_EQ(granted(founding), second);

  // Added again it is a new identity, and stands; that one removed, by its record's URL alone, it is gone.
  entries.erase(withdrawn_key(seeded));
  const auto again = issuer_key(IssuerIdentity{7});
  entries[again] = encode(TrustedIssuer{"https://a.example", ""});
  entries[withdrawn_key(again)] = encode_withdrawal();
  EXPECT_EQ(granted(founding), second);
  entries[issuer_key(IssuerIdentity{8})] = encode(TrustedIssuer{"https://a.example", ""});
  EXPECT_EQ(granted(founding), both);
}

}  // namespace
}  // namespace aonbharr::node
