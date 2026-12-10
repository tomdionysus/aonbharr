//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/new_tenant.h"

#include <cstdint>
#include <span>
#include <string_view>

#include "aonbharr/serve/upload_key.h"
#include "dannan/encoding/base.h"
#include "dannan/identity/durable_file.h"

namespace aonbharr::serve {

dannan::identity::Secret leave_new_tenant(const NewTenant& asked, const dannan::identity::Secret& secret, const dannan::storage::Path& directory,
                                          dannan::storage::FileSystem& files) {
  names::Tenant tenant = asked.tenant;
  // Refuses an id outside the grammar, so what names the file below is never a path.
  tenant.upload_keys = {{asked.key_id, upload_key_verifier(asked.id, asked.key_id, secret), "/"}};
  const auto record = names::encode(tenant);
  dannan::identity::durable_create_file(directory / asked.id, std::string_view(reinterpret_cast<const char*>(record.data()), record.size()), files);
  const auto token = asked.key_id + "." + dannan::encoding::base64url(secret.reveal());
  return dannan::identity::Secret(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(token.data()), token.size()));
}

}  // namespace aonbharr::serve
