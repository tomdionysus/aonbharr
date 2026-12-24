//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_holding.h"

#include <algorithm>
#include <vector>

#include "aonbharr/names/tenant.h"

namespace aonbharr::names {
namespace {

// The answerer's state, one byte.
constexpr uint8_t state_behind = 0;
constexpr uint8_t state_no_record = 1;
constexpr uint8_t state_record = 2;

constexpr std::size_t question_max_bytes = 256;

std::string listed(const std::set<dannan::identity::NodeId>& ids) {
  std::string out;
  for (const auto& id : ids) out += (out.empty() ? "" : ", ") + dannan::identity::to_string(id);
  return out;
}

// Whom a member behind lags, or else did not hear from.
std::string lagging(const TenantHolding& holding) {
  if (!holding.lags.empty()) return ", which lags " + listed(holding.lags);
  if (!holding.unheard.empty()) return ", which did not hear from " + listed(holding.unheard);
  return {};
}

void write_ids(dannan::net::Writer& out, const std::set<dannan::identity::NodeId>& ids) {
  out.u32(static_cast<uint32_t>(ids.size()));
  for (const auto& id : ids) out.fixed(id.bytes);
}

// Ascending, each once: one encoding for each set.
std::set<dannan::identity::NodeId> read_ids(dannan::net::Reader& in) {
  std::set<dannan::identity::NodeId> ids;
  for (uint32_t count = in.u32(); count > 0; --count) {
    dannan::identity::NodeId id;
    id.bytes = in.fixed<16>();
    if (!ids.empty() && !(*ids.rbegin() < id)) throw BadTenant("tenant holding: a peer named twice or out of order");
    ids.insert(ids.end(), id);
  }
  return ids;
}

// The peers for which `is` holds, by id.
template <class Is>
std::string named(const TenantAnswers& answers, Is is) {
  std::string out;
  for (const auto& [id, holding] : answers.peers) {
    if (is(holding)) out += (out.empty() ? "" : ", ") + dannan::identity::to_string(id);
  }
  return out;
}

// "a", "a and b", "a, b and c".
std::string joined(const std::vector<std::string>& names) {
  std::string out;
  for (std::size_t i = 0; i < names.size(); ++i) out += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
  return out;
}

// The first member stood down on some of the members that answered and not on others, with where it
// is and where it is not; empty when they all agree.
std::string stood_down_apart(const TenantAnswers& answers) {
  std::set<dannan::identity::NodeId> any = answers.own.departed;
  for (const auto& [id, holding] : answers.peers) any.insert(holding.departed.begin(), holding.departed.end());
  for (const auto& gone : any) {
    std::vector<std::string> on;
    std::vector<std::string> not_on;
    (answers.own.departed.contains(gone) ? on : not_on).push_back("this node");
    for (const auto& [id, holding] : answers.peers) (holding.departed.contains(gone) ? on : not_on).push_back(dannan::identity::to_string(id));
    if (!not_on.empty())
      return dannan::identity::to_string(gone) + " is stood down on " + joined(on) + ", and not on " + joined(not_on) +
             ": stand it down there too (aonbharrd stand-down), or bring it back";
  }
  return {};
}

}  // namespace

// The stand-downs come first: where they differ, a member silent here may be one stood down there.
std::string disagreement(const TenantAnswers& answers) {
  if (auto apart = stood_down_apart(answers); !apart.empty()) return apart;
  if (!answers.silent.empty()) {
    std::string out;
    for (const auto& [id, why] : answers.silent) out += (out.empty() ? "" : ", ") + dannan::identity::to_string(id) + " did not answer (" + why + ")";
    return out;
  }
  if (const auto other = named(answers, [&](const TenantHolding& peer) { return peer.roster != answers.own.roster; }); !other.empty())
    return "the agreed roster here is not that of " + other;
  if (!answers.own.current) {
    if (!answers.own.lags.empty()) return "this node lags its peers: " + listed(answers.own.lags);
    if (!answers.own.unheard.empty()) return "this node is not known to be caught up, as it did not hear from " + listed(answers.own.unheard);
    return "this node is behind its peers";
  }
  std::string behind;
  for (const auto& [id, holding] : answers.peers) {
    if (!holding.current) behind += (behind.empty() ? "" : "; ") + dannan::identity::to_string(id) + lagging(holding);
  }
  if (!behind.empty()) return "behind its peers: " + behind;
  if (const auto other = named(answers, [&](const TenantHolding& peer) { return peer.held != answers.own.held; }); !other.empty())
    return "another record is held by " + other;
  return {};
}

TenantHolding behind(const dannan::identity::Hash256& roster, const dagda::CaughtUp& with) {
  TenantHolding out;
  out.roster = roster;
  for (const auto& one : with.behind) out.lags.insert(one.peer);
  out.unheard.insert(with.unheard.begin(), with.unheard.end());
  return out;
}

dannan::identity::Hash256 entry_digest(std::vector<dannan::identity::Hash256> tokens) {
  std::sort(tokens.begin(), tokens.end(), [](const auto& a, const auto& b) { return a.bytes < b.bytes; });
  dannan::identity::Sha256Hasher hasher;
  for (const auto& token : tokens) hasher.update(token.bytes);
  return hasher.finish();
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
  if (holding.current && (!holding.lags.empty() || !holding.unheard.empty())) throw BadTenant("tenant holding: peers lagged by a member that is current");
  dannan::net::Writer out;
  out.u8(tenant_holding_format);
  out.fixed(holding.roster.bytes);
  if (!holding.current) {
    out.u8(state_behind);
    write_ids(out, holding.lags);
    write_ids(out, holding.unheard);
  } else if (!holding.held) {
    out.u8(state_no_record);
  } else {
    out.u8(state_record);
    out.fixed(holding.held->bytes);
  }
  write_ids(out, holding.departed);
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
    if (!holding.current) {
      holding.lags = read_ids(in);
      holding.unheard = read_ids(in);
    }
    if (state == state_record) holding.held.emplace().bytes = in.fixed<32>();
    holding.departed = read_ids(in);
    in.finish();
  } catch (const dannan::net::DecodeError& error) {
    throw BadTenant(std::string("tenant holding: ") + error.what());
  }
  return holding;
}

}  // namespace aonbharr::names
