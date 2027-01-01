//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/node/administrators_seed.h"

#include <algorithm>
#include <set>
#include <utility>

namespace aonbharr::node {
namespace {

using dannan::net::Bytes;

const Bytes seeding{administrator_format, 1};
const Bytes nothing_to_seed{administrator_format, 2};

}  // namespace

IssuerIdentity seeded_issuer(const std::string& founding, const std::string& url, const dannan::crypto::Hash& hash) {
  if (founding.empty()) throw BadAdministrator("administrator: a seed without a founding");
  dannan::net::Writer out;
  out.string("aonbharr.administrators.issuer");
  out.string(founding);
  out.string(url);
  const Bytes digest = hash.digest(out.take());
  IssuerIdentity identity{};
  if (digest.size() < identity.size()) throw BadAdministrator("administrator: a hash too short for an identity");
  std::copy_n(digest.begin(), identity.size(), identity.begin());
  return identity;
}

SeedStep next_seed_step(const std::map<std::string, Bytes>& entries, const AdministratorsSeed& seed, const std::string& founding, EarlierAdministrators earlier,
                        const dannan::crypto::Hash& hash) {
  SeedStep step;
  const auto judged = entries.find(std::string(seed_judged_key));
  if (entries.contains(std::string(seed_finished_key)) || (judged != entries.end() && judged->second == nothing_to_seed)) {
    step.finished = true;
    return step;
  }
  if (judged != entries.end() && judged->second != seeding) {
    step.waits = "the mark of the administrators' seed cannot be read";
    return step;
  }
  if (judged == entries.end() && earlier == EarlierAdministrators::not_known) {
    step.waits = "a node the founding names could not say whether it holds administrators";
    return step;
  }
  if (judged == entries.end() && earlier == EarlierAdministrators::held) {
    step.writes.emplace(seed_judged_key, nothing_to_seed);
    return step;
  }

  std::map<std::string, Bytes> records;
  for (const auto& token : seed.tokens) records.insert_or_assign(token_key(token.digest), encode(token));
  for (const auto& issuer : seed.issuers) records.insert_or_assign(issuer_key(seeded_issuer(founding, issuer.url, hash)), encode(issuer));
  if (judged == entries.end()) {
    step.writes.emplace(seed_judged_key, seeding);
    return step;
  }
  std::erase_if(records, [&entries](const auto& record) { return entries.contains(record.first) || entries.contains(withdrawn_key(record.first)); });
  if (records.empty()) records.emplace(seed_finished_key, Bytes{administrator_format});
  step.writes = std::move(records);
  return step;
}

AdministratorsSeed still_granted(AdministratorsSeed setting, const std::map<std::string, Bytes>& entries, const std::string& founding,
                                 const dannan::crypto::Hash& hash) {
  const auto withdrawn = [&entries](const std::string& key) { return entries.contains(withdrawn_key(key)); };
  std::set<std::string> standing;
  for (const auto& issuer : administrators_of(entries).issuers) standing.insert(issuer.url);
  std::set<std::string> gone;
  for (const auto& url : withdrawn_issuers(entries)) gone.insert(url);

  std::erase_if(setting.tokens, [&](const auto& token) { return withdrawn(token_key(token.digest)); });
  std::erase_if(setting.issuers, [&](const auto& issuer) {
    if (standing.contains(issuer.url)) return false;
    return gone.contains(issuer.url) || (!founding.empty() && withdrawn(issuer_key(seeded_issuer(founding, issuer.url, hash))));
  });
  return setting;
}

}  // namespace aonbharr::node
