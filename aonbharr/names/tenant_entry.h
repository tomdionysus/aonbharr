//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What a tenant's key in `aonbharr.tenants` holds, read as one tenant. The key holds one record, or
// after a split in which both sides wrote it, more, until an administrator settles them (the
// namespace note, "Two records for one tenant"). What is served meanwhile is standing_tenant()
// (names/tenant.h), and the entry is named by the digest of all its registers, as one register's
// version no longer names it.

#include <cstddef>
#include <string>

#include "aonbharr/names/tenant.h"
#include "dagda/heads/register_map.h"
#include "dannan/identity/crypto.h"

namespace aonbharr::names {

struct TenantEntry {
  Tenant tenant;                     // what is served
  std::size_t records = 1;           // more than one: not settled
  bool retired = false;              // some record held is a retired one, which no write undoes
  dannan::identity::Hash256 digest;  // entry_digest() of the registers held (names/tenant_holding.h)

  bool operator==(const TenantEntry&) const = default;
};

// The name of what `read` holds, as a read answered it, its siblings included. Decodes nothing.
dannan::identity::Hash256 digest_of(const dagda::heads::Register& read);

// Throws BadTenant when any record of it cannot be read: which key was withdrawn could then not be told.
TenantEntry tenant_entry(const dagda::heads::Register& read);

// Why `wanted` is not written over what is held, or nothing when it may be. A retired tenant never
// becomes a live one, and records that are all live are not settled into one that reads as retired:
// that is two administrators' changes adding up to a retirement neither of them asked for.
std::string why_not_written(const TenantEntry& held, const Tenant& wanted);

// The bytes of every record it holds, for a bound on what is kept.
std::size_t bytes_held(const dagda::heads::Register& read) noexcept;

}  // namespace aonbharr::names
