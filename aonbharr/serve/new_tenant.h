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
// The record holds the key's verifier and never the key, which is returned once the record is
// durable and is held nowhere else.

#include <string>

#include "aonbharr/names/tenant.h"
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

}  // namespace aonbharr::serve
