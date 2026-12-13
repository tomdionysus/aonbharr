//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// A tenant and its first upload key, left by `aonbharrd add-tenant` for the daemon to write (the
// namespace note, "The first tenants"), until Lugh's sign-in exists. The command runs before any
// node, so it cannot reach the store: it leaves the record in a directory of the node's state, and
// names/tenant_intake.h takes it from there.
//
// `aonbharrd set-tenant` leaves a change to a tenant in the same place and for the same reason: it may
// run while the daemon does, and only the daemon has the store.
//
// The record holds the key's verifier and never the key, which is returned once the record is
// durable and is held nowhere else.

#include <string>

#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_change.h"
#include "dannan/identity/secure_memory.h"
#include "dannan/storage/file_system.h"

namespace aonbharr::serve {

struct NewTenant {
  std::string id;
  std::string key_id;
  names::Tenant tenant;  // its upload keys are replaced by the one made
};

// Leaves `asked` in `directory`, made 0700 if it is absent, as a file of 0600 named by the tenant's
// id, with one key of scope `/` opened by `secret`. Returns the token that presents it
// (serve/upload_key.h). Waits on the disk. Throws names::BadTenant or std::invalid_argument for what
// a record cannot carry, std::filesystem::filesystem_error (file_exists) when that id is already
// waiting, and std::runtime_error when the disk fails: then no token is returned and nothing is
// replaced.
dannan::identity::Secret leave_new_tenant(const NewTenant& asked, const dannan::identity::Secret& secret, const dannan::storage::Path& directory,
                                          dannan::storage::FileSystem& files);

// Leaves `change` to the tenant `id` in `directory`, as the file `<id>.change`, made as the record's
// is, and returns its path. Waits on the disk. Throws names::BadTenant for what no record could
// carry, std::invalid_argument for an id outside the grammar, std::filesystem::filesystem_error
// (file_exists) while another change waits for that tenant, and std::runtime_error when the disk
// fails; nothing is replaced.
dannan::storage::Path leave_tenant_change(const std::string& id, const names::TenantChange& change, const dannan::storage::Path& directory,
                                          dannan::storage::FileSystem& files);

}  // namespace aonbharr::serve
