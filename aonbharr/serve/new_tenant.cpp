//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/new_tenant.h"

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string_view>

#include "aonbharr/serve/upload_key.h"
#include "dannan/encoding/base.h"
#include "dannan/identity/durable_file.h"

namespace aonbharr::serve {
namespace {

std::string_view text_of(const dannan::net::Bytes& bytes) { return {reinterpret_cast<const char*>(bytes.data()), bytes.size()}; }

}  // namespace

dannan::identity::Secret leave_new_tenant(const NewTenant& asked, const dannan::identity::Secret& secret, const dannan::storage::Path& directory,
                                          dannan::storage::FileSystem& files) {
  names::Tenant tenant = asked.tenant;
  // Refuses an id outside the grammar, so what names the file below is never a path.
  tenant.upload_keys = {{asked.key_id, upload_key_verifier(asked.id, asked.key_id, secret), "/"}};
  const auto record = names::encode(tenant);
  dannan::identity::durable_create_file(directory / asked.id, text_of(record), files);
  const auto token = asked.key_id + "." + dannan::encoding::base64url(secret.reveal());
  return dannan::identity::Secret(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(token.data()), token.size()));
}

dannan::storage::Path leave_tenant_change(const std::string& id, const names::TenantChange& change, const dannan::storage::Path& directory,
                                          dannan::storage::FileSystem& files) {
  if (!names::is_tenant_id(id)) throw std::invalid_argument("a tenant id outside the grammar");
  const auto path = directory / (id + std::string(names::tenant_change_suffix));
  dannan::identity::durable_create_file(path, text_of(names::encode(change)), files);
  return path;
}

}  // namespace aonbharr::serve
