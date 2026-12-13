//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_holding.h"

#include "aonbharr/names/tenant.h"

namespace aonbharr::names {
namespace {

// The answerer's state, one byte.
constexpr uint8_t state_behind = 0;
constexpr uint8_t state_no_record = 1;
constexpr uint8_t state_record = 2;

constexpr std::size_t question_max_bytes = 256;

// The peers for which `is` holds, by id.
template <class Is>
std::string named(const TenantAnswers& answers, Is is) {
  std::string out;
  for (const auto& [id, holding] : answers.peers) {
    if (is(holding)) out += (out.empty() ? "" : ", ") + dannan::identity::to_string(id);
  }
  return out;
}

}  // namespace

std::string disagreement(const TenantAnswers& answers) {
  if (!answers.silent.empty()) {
    std::string out;
    for (const auto& [id, why] : answers.silent) out += (out.empty() ? "" : ", ") + dannan::identity::to_string(id) + " did not answer (" + why + ")";
    return out;
  }
  if (const auto other = named(answers, [&](const TenantHolding& peer) { return peer.roster != answers.own.roster; }); !other.empty())
    return "the agreed roster here is not that of " + other;
  if (!answers.own.current) return "this node is behind its peers";
  if (const auto behind = named(answers, [](const TenantHolding& peer) { return !peer.current; }); !behind.empty()) return "behind its peers: " + behind;
  if (const auto other = named(answers, [&](const TenantHolding& peer) { return peer.held != answers.own.held; }); !other.empty())
    return "another record is held by " + other;
  return {};
}

dannan::identity::Hash256 roster_digest(const std::set<dannan::identity::NodeId>& members) {
  dannan::identity::Sha256Hasher hasher;
  for (const auto& id : members) hasher.update(id.bytes);
  return hasher.finish();
}

dannan::net::Bytes encode_tenant_question(const std::string& tenant) {
  if (!is_tenant_id(tenant)) throw BadTenant("tenant question: not a tenant's id");
  dannan::net::Writer out;
  out.u8(tenant_holding_format);
  out.string(tenant);
  return out.take();
}

std::string decode_tenant_question(std::span<const uint8_t> bytes) {
  std::string tenant;
  try {
    dannan::net::Reader in(bytes);
    if (in.u8() != tenant_holding_format) throw BadTenant("tenant question: an unknown format");
    tenant = in.string(question_max_bytes);
    in.finish();
  } catch (const dannan::net::DecodeError& error) {
    throw BadTenant(std::string("tenant question: ") + error.what());
  }
  if (!is_tenant_id(tenant)) throw BadTenant("tenant question: not a tenant's id");
  return tenant;
}

dannan::net::Bytes encode(const TenantHolding& holding) {
  if (holding.held && !holding.current) throw BadTenant("tenant holding: a record from a member that is behind");
  dannan::net::Writer out;
  out.u8(tenant_holding_format);
  out.fixed(holding.roster.bytes);
  if (!holding.current) {
    out.u8(state_behind);
  } else if (!holding.held) {
    out.u8(state_no_record);
  } else {
    out.u8(state_record);
    out.u64(holding.held->version.stamp);
    out.fixed(holding.held->version.node.bytes);
    out.fixed(holding.held->digest.bytes);
  }
  return out.take();
}

TenantHolding decode_tenant_holding(std::span<const uint8_t> bytes) {
  TenantHolding holding;
  try {
    dannan::net::Reader in(bytes);
    if (in.u8() != tenant_holding_format) throw BadTenant("tenant holding: an unknown format");
    holding.roster.bytes = in.fixed<32>();
    const uint8_t state = in.u8();
    if (state > state_record) throw BadTenant("tenant holding: an unknown state");
    holding.current = state != state_behind;
    if (state == state_record) {
      auto& held = holding.held.emplace();
      held.version.stamp = in.u64();
      held.version.node.bytes = in.fixed<16>();
      held.digest.bytes = in.fixed<32>();
    }
    in.finish();
  } catch (const dannan::net::DecodeError& error) {
    throw BadTenant(std::string("tenant holding: ") + error.what());
  }
  return holding;
}

}  // namespace aonbharr::names
