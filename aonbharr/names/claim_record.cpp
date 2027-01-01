//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/claim_record.h"

#include <set>

namespace aonbharr::names {
namespace {

constexpr std::size_t field_max_bytes = 512;
constexpr std::size_t version_max_bytes = 1024;  // Dagda's EntryVersion::max_bytes

void check(const ClaimRecord& claim) {
  if (claim.field.empty() || claim.field.size() > field_max_bytes) throw BadTenant("claim: a field name of no bytes or too many");
  if (claim.version.empty() || claim.version.size() > version_max_bytes) throw BadTenant("claim: a version of no bytes or too many");
}

}  // namespace

dannan::net::Bytes encode_claim(const ClaimRecord& claim) {
  check(claim);
  dannan::net::Writer out;
  out.u8(claim_record_format);
  for (const uint8_t byte : claim.identity) out.u8(byte);
  out.string(claim.field);
  out.bytes(claim.version);
  return out.take();
}

ClaimRecord decode_claim(std::span<const uint8_t> bytes) {
  try {
    dannan::net::Reader in(bytes);
    if (in.u8() != claim_record_format) throw BadTenant("claim: an unknown format");
    ClaimRecord out;
    for (uint8_t& byte : out.identity) byte = in.u8();
    out.field = in.string(field_max_bytes);
    const auto version = in.view_bytes(version_max_bytes);
    out.version.assign(version.begin(), version.end());
    in.finish();
    check(out);
    return out;
  } catch (const dannan::net::DecodeError& error) {
    throw BadTenant(std::string("claim: ") + error.what());
  }
}

std::string asking_field(const TenantIdentity& identity, const TenantEntries& entries, const std::string& key) {
  const std::string field = key.starts_with(name_key("")) ? "name" : key;
  return entries.contains(identity_text(identity) + "/" + field) ? field : "made";
}

ClaimsDue claims_due(const TenantEntries& entries, const std::map<std::string, ClaimRead>& decided) {
  const auto here = tenants_of(entries);
  std::map<std::string, std::set<TenantIdentity>> wanted;
  for (const auto& [identity, tenant] : here.tenants)
    for (const auto& key : claims_of(identity, tenant, {}).to_take) wanted[key].insert(identity);

  const auto confirmed = [&](const std::string& key, const TenantIdentity& identity) {
    const auto read = decided.find(key);
    return read != decided.end() && read->second.claim.identity == identity && read->second.seen == EntrySeen::stands &&
           read->second.claim.field == asking_field(identity, entries, key);
  };

  ClaimsDue out;
  for (const auto& [key, tenants] : wanted)
    if (!decided.contains(key))
      for (const auto& identity : tenants) out.take.emplace_back(key, identity);

  for (const auto& [key, read] : decided) {
    const auto& holder = read.claim.identity;
    if (here.ended.contains(holder)) {  // an end is never undone, so it needs no version
      out.give_up.emplace_back(key, holder);
      continue;
    }
    const auto tenant = here.tenants.find(holder);
    if (tenant == here.tenants.end() || read.seen == EntrySeen::cannot_say || read.seen == EntrySeen::not_seen) continue;
    const auto asked = wanted.find(key);
    if (asked != wanted.end() && asked->second.contains(holder)) {
      if (!confirmed(key, holder)) out.rewrite.emplace_back(key, holder);
      continue;
    }
    // A name goes only once the new one is had, or a rename that loses has nothing to go back to; but at once
    // when another tenant asks for it. A host is replaced by nothing.
    const bool is_name = key.starts_with(name_key(""));
    if (!is_name || asked != wanted.end() || confirmed(name_key(tenant->second.name), holder)) out.give_up.emplace_back(key, holder);
  }
  return out;
}

std::vector<ClaimsDue::Claim> claims_unseen(const TenantEntries& entries, const std::map<std::string, ClaimRead>& decided) {
  const auto here = tenants_of(entries);
  std::vector<ClaimsDue::Claim> out;
  for (const auto& [key, read] : decided) {
    const auto& holder = read.claim.identity;
    if ((read.seen != EntrySeen::cannot_say && read.seen != EntrySeen::not_seen) || here.ended.contains(holder)) continue;
    if (const auto tenant = here.tenants.find(holder); tenant != here.tenants.end() && claims_of(holder, tenant->second, {}).states.contains(key)) continue;
    out.emplace_back(key, holder);
  }
  return out;
}

}  // namespace aonbharr::names
