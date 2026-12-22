//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What one member asks another about a tenant's record, and the answer: the wire format of the
// question a tenant's change puts to every member (names/tenant_intake.h). A commit's evidence is its
// writer's alone, so only the members can say that they hold what was written.
//
// The answer carries the record's version and its digest, so that two records never count as one, and
// a digest of the agreed roster the answerer keeps: each node keeps its own, and one with a shorter
// roster than its peers would ask too few. It never carries the record. A member that has not caught
// up names the peers it lags and those it did not hear from, so that a refusal says where it lies.
// Each answer names the members its node has stood down (node/stand_down.h): those are not asked,
// so members that do not agree on them would ask different sets, and are named (Tom, 2026-12-22).
//
// Both decoders are parsers of untrusted input, with one encoding for each value.

#include <compare>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>

#include "dagda/context.h"
#include "dagda/heads/register_map.h"
#include "dannan/identity/crypto.h"
#include "dannan/identity/node_id.h"
#include "dannan/net/codec.h"

namespace aonbharr::names {

inline constexpr uint8_t tenant_holding_format = 3;

// One record as a member holds it.
struct HeldTenant {
  dagda::heads::RegisterVersion version;
  dannan::identity::Hash256 digest;  // of the record's bytes

  bool operator==(const HeldTenant&) const = default;
};

struct TenantHolding {
  dannan::identity::Hash256 roster;  // roster_digest() of the answerer's agreed roster
  bool current = false;              // it had caught up with its own peers when it looked
  std::optional<HeldTenant> held;    // none: no record; always none when not current
  // Not current: the peers it lags, holders alive and ahead that repair brings it level with, and
  // those it did not hear from, which says nothing of the data. Always empty when current.
  std::set<dannan::identity::NodeId> lags;
  std::set<dannan::identity::NodeId> unheard;
  // The members of its agreed roster that do not vote and cannot be reached, stood down by the
  // operator or gone by their own word: Dannan's departed. Not asked.
  std::set<dannan::identity::NodeId> departed;

  bool operator==(const TenantHolding&) const = default;
};

// What every member of a node's agreed roster said of one tenant's record.
struct TenantAnswers {
  TenantHolding own;
  std::map<dannan::identity::NodeId, TenantHolding> peers;
  std::map<dannan::identity::NodeId, std::string> silent;  // the members that gave no answer, and why

  bool operator==(const TenantAnswers&) const = default;
};

// Why the members cannot be said to hold one record, naming those it lies with; empty when they all
// hold what this node does, or none does.
std::string disagreement(const TenantAnswers& answers);

// A member that has not caught up, as Dagda says of it: each peer once, however many heads it lacks.
TenantHolding behind(const dannan::identity::Hash256& roster, const dagda::CaughtUp& with);

// The same for the same members, on every node.
dannan::identity::Hash256 roster_digest(const std::set<dannan::identity::NodeId>& members);

// Throws BadTenant for what is not a tenant's id.
dannan::net::Bytes encode_tenant_question(const std::string& tenant);
// The tenant asked about. Throws BadTenant for anything but exactly one format 3 question.
std::string decode_tenant_question(std::span<const uint8_t> bytes);

// Throws BadTenant for a record held by one that is not current, or peers named by one that is.
dannan::net::Bytes encode(const TenantHolding& holding);
// Throws BadTenant for anything but exactly one format 3 answer.
TenantHolding decode_tenant_holding(std::span<const uint8_t> bytes);

}  // namespace aonbharr::names
