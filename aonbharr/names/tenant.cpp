//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant.h"

#include <string>
#include <utility>

#include "aonbharr/names/path.h"

namespace aonbharr::names {
namespace {

// Is the text exactly one path's normal form?
bool normal_path(const std::string& path) {
  try {
    return normalise_path(path) == path;
  } catch (const BadPath&) {
    return false;
  }
}

bool is_index(const std::string& index) {
  if (index.empty()) return true;
  if (index.size() > index_max_bytes || index == "." || index == ".." || index.find('/') != std::string::npos) return false;
  return normal_path("/" + index);
}

bool is_scope(const std::string& scope) { return scope.size() <= scope_max_bytes && normal_path(scope); }

void check(const Tenant& tenant) {
  for (std::size_t i = 0; i < tenant.hosts.size(); ++i) {
    if (!is_host(tenant.hosts[i])) throw BadTenant("tenant: a host name outside the grammar");
    if (i > 0 && tenant.hosts[i - 1] >= tenant.hosts[i]) throw BadTenant("tenant: hosts out of order or repeated");
  }
  if (tenant.durability != Durability::replicated && tenant.durability != Durability::durable) throw BadTenant("tenant: an unknown durability");
  const CachePolicy& cache = tenant.cache;
  if (cache.inherit) throw BadTenant("tenant: a cache default that inherits");
  if (!is_index(tenant.index)) throw BadTenant("tenant: an index name that is not one segment in normal form");
  for (std::size_t i = 0; i < tenant.upload_keys.size(); ++i) {
    const UploadKey& key = tenant.upload_keys[i];
    if (!is_tenant_id(key.id)) throw BadTenant("tenant: an upload key id outside the grammar");
    if (i > 0 && tenant.upload_keys[i - 1].id >= key.id) throw BadTenant("tenant: upload keys out of order or repeated");
    if (!is_scope(key.scope)) throw BadTenant("tenant: an upload key scope that is not a path in normal form");
  }
}

}  // namespace

bool is_tenant_id(std::string_view id) {
  if (id.empty() || id.size() > label_max_bytes || id.front() == '-' || id.back() == '-') return false;
  for (const char c : id)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
  return true;
}

bool is_host(std::string_view host) {
  if (host.empty() || host.size() > host_max_bytes) return false;
  if (host.starts_with("*.")) host.remove_prefix(2);
  std::size_t start = 0;
  while (true) {
    const std::size_t end = host.find('.', start);
    if (!is_tenant_id(host.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start))) return false;
    if (end == std::string_view::npos) return true;
    start = end + 1;
  }
}

dannan::net::Bytes encode(const Tenant& tenant) {
  check(tenant);
  if (tenant.hosts.size() > UINT16_MAX || tenant.upload_keys.size() > UINT16_MAX) throw BadTenant("tenant: past the bound");
  dannan::net::Writer out;
  out.u8(tenant_format);
  out.u16(static_cast<uint16_t>(tenant.hosts.size()));
  for (const auto& host : tenant.hosts) out.string(host);
  out.u8(static_cast<uint8_t>(tenant.durability));
  out.u64(tenant.entries_max);
  out.u64(tenant.upload_max);
  write_cache(out, tenant.cache);
  out.string(tenant.index);
  out.u16(static_cast<uint16_t>(tenant.upload_keys.size()));
  for (const auto& key : tenant.upload_keys) {
    out.string(key.id);
    out.fixed(key.verifier);
    out.string(key.scope);
  }
  if (out.data().size() > tenant_max_bytes) throw BadTenant("tenant: past the bound");
  return out.take();
}

Tenant decode_tenant(std::span<const uint8_t> bytes) {
  if (bytes.size() > tenant_max_bytes) throw BadTenant("tenant: past the bound");
  Tenant tenant;
  try {
    dannan::net::Reader in(bytes);
    if (in.u8() != tenant_format) throw BadTenant("tenant: an unknown format");
    const uint16_t hosts = in.u16();
    // Each host takes at least its length; a count past what remains cannot be met.
    if (hosts > in.remaining() / 4) throw BadTenant("tenant: more hosts than bytes");
    for (uint16_t i = 0; i < hosts; ++i) tenant.hosts.push_back(in.string(host_max_bytes));
    const uint8_t durability = in.u8();
    if (durability != static_cast<uint8_t>(Durability::replicated) && durability != static_cast<uint8_t>(Durability::durable))
      throw BadTenant("tenant: an unknown durability");
    tenant.durability = static_cast<Durability>(durability);
    tenant.entries_max = in.u64();
    tenant.upload_max = in.u64();
    tenant.cache = read_cache(in);
    tenant.index = in.string(index_max_bytes);
    const uint16_t keys = in.u16();
    if (keys > in.remaining() / (4 + 32 + 4)) throw BadTenant("tenant: more upload keys than bytes");
    for (uint16_t i = 0; i < keys; ++i) {
      UploadKey key;
      key.id = in.string(label_max_bytes);
      key.verifier = in.fixed<32>();
      key.scope = in.string(scope_max_bytes);
      tenant.upload_keys.push_back(std::move(key));
    }
    in.finish();
  } catch (const dannan::net::DecodeError& error) {
    throw BadTenant(std::string("tenant: ") + error.what());
  }
  check(tenant);
  return tenant;
}

}  // namespace aonbharr::names
