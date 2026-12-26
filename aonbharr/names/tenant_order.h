//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What a file the operator leaves for the daemon says (names/tenant_files.h): a tenant to add, or a change
// to one. The file's name is the tenant's, a change's with `.change` after it.
//
// Each can be made again after a crash or a write whose end was not learnt. An add carries the identity its
// tenant is to have, drawn when the file is written, so made twice it writes the same keys. A change, once
// begun, carries the identity it is made to and what the fields it names held before, so it is made again
// only over those and never over another's later write.
//
// decode_tenant_order() is a parser of untrusted input, with one encoding for each order.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_change.h"
#include "aonbharr/names/tenant_fields.h"
#include "dannan/net/codec.h"

namespace aonbharr::names {

inline constexpr uint8_t tenant_order_format = 1;
// A change and what it found, or a record, with what goes around them.
inline constexpr std::size_t tenant_order_max_bytes = 2 * tenant_change_max_bytes + tenant_max_bytes + 64;

struct TenantAdd {
  TenantIdentity identity{};
  Tenant record;

  bool operator==(const TenantAdd&) const = default;
};

struct TenantEdit {
  struct Begun {
    TenantIdentity identity{};
    TenantChange before;  // held_fields()

    bool operator==(const Begun&) const = default;
  };
  TenantChange change;         // its own base is not used, and is refused
  std::optional<Begun> begun;  // the daemon's, never the command's

  bool operator==(const TenantEdit&) const = default;
};

using TenantOrder = std::variant<TenantAdd, TenantEdit>;

// Throws BadTenant for a record or a change that cannot be encoded.
dannan::net::Bytes encode(const TenantOrder& order);
// Throws BadTenant for anything but exactly one format 1 order.
TenantOrder decode_tenant_order(std::span<const uint8_t> bytes);

}  // namespace aonbharr::names
