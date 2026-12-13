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

bool is_header_value(const TenantHeader& header) {
  const std::string& value = header.value;
  if (value.empty() || value.size() > header_value_max_bytes || value.front() == ' ' || value.back() == ' ') return false;
  for (const char c : value)
    if (c < 0x20 || c > 0x7e) return false;
  return header.name != SecurityHeader::content_type_options || value == "nosniff";
}

void check_fallback(const Tenant& tenant) {
  if (!tenant.fallback.empty() && (tenant.fallback.back() == '/' || !normal_path(tenant.fallback)))
    throw BadTenant("tenant: a fallback that is not a file's path in normal form");
  if (tenant.fallback.empty() && !tenant.fallback_except.empty()) throw BadTenant("tenant: exceptions without a fallback");
  for (std::size_t i = 0; i < tenant.fallback_except.size(); ++i) {
    if (!is_scope(tenant.fallback_except[i])) throw BadTenant("tenant: a fallback exception that is not a path in normal form");
    if (i > 0 && tenant.fallback_except[i - 1] >= tenant.fallback_except[i]) throw BadTenant("tenant: fallback exceptions out of order or repeated");
  }
}

void check_headers(const Tenant& tenant) {
  std::size_t together = 0;
  for (std::size_t i = 0; i < tenant.headers.size(); ++i) {
    const TenantHeader& header = tenant.headers[i];
    const auto name = header_name(header.name);
    if (name.empty()) throw BadTenant("tenant: an unknown header");
    if (i > 0 && tenant.headers[i - 1].name >= header.name) throw BadTenant("tenant: headers out of order or repeated");
    if (!is_header_value(header)) throw BadTenant("tenant: a value " + std::string(name) + " may not have");
    together += name.size() + 2 + header.value.size() + 2;
  }
  if (together > headers_max_bytes) throw BadTenant("tenant: the headers are past their bound together");
}

void check(const Tenant& tenant) {
  for (std::size_t i = 0; i < tenant.hosts.size(); ++i) {
    if (!is_host(tenant.hosts[i])) throw BadTenant("tenant: a host name outside the grammar");
    if (i > 0 && tenant.hosts[i - 1] >= tenant.hosts[i]) throw BadTenant("tenant: hosts out of order or repeated");
  }
  if (tenant.durability != Durability::replicated && tenant.durability != Durability::durable) throw BadTenant("tenant: an unknown durability");
  const CachePolicy& cache = tenant.cache;
  if (cache.inherit) throw BadTenant("tenant: a cache default that inherits");
  if (!is_index(tenant.index)) throw BadTenant("tenant: an index name that is not one segment in normal form");
  check_fallback(tenant);
  check_headers(tenant);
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

std::string_view header_name(SecurityHeader header) {
  switch (header) {
    case SecurityHeader::content_security_policy:
      return "Content-Security-Policy";
    case SecurityHeader::content_security_policy_report_only:
      return "Content-Security-Policy-Report-Only";
    case SecurityHeader::content_type_options:
      return "X-Content-Type-Options";
    case SecurityHeader::referrer_policy:
      return "Referrer-Policy";
    case SecurityHeader::permissions_policy:
      return "Permissions-Policy";
    case SecurityHeader::frame_options:
      return "X-Frame-Options";
    case SecurityHeader::strict_transport_security:
      return "Strict-Transport-Security";
    case SecurityHeader::opener_policy:
      return "Cross-Origin-Opener-Policy";
    case SecurityHeader::embedder_policy:
      return "Cross-Origin-Embedder-Policy";
    case SecurityHeader::resource_policy:
      return "Cross-Origin-Resource-Policy";
  }
  return {};
}

dannan::net::Bytes encode(const Tenant& tenant) {
  check(tenant);
  if (tenant.hosts.size() > UINT16_MAX || tenant.fallback_except.size() > UINT16_MAX || tenant.upload_keys.size() > UINT16_MAX)
    throw BadTenant("tenant: past the bound");
  dannan::net::Writer out;
  out.u8(tenant_format);
  out.u16(static_cast<uint16_t>(tenant.hosts.size()));
  for (const auto& host : tenant.hosts) out.string(host);
  out.u8(static_cast<uint8_t>(tenant.durability));
  out.u64(tenant.entries_max);
  out.u64(tenant.upload_max);
  write_cache(out, tenant.cache);
  out.string(tenant.index);
  out.string(tenant.fallback);
  out.u16(static_cast<uint16_t>(tenant.fallback_except.size()));
  for (const auto& prefix : tenant.fallback_except) out.string(prefix);
  out.u8(static_cast<uint8_t>(tenant.headers.size()));  // check() allows each code once
  for (const auto& header : tenant.headers) {
    out.u8(static_cast<uint8_t>(header.name));
    out.string(header.value);
  }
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
    tenant.fallback = in.string(path_max_bytes);
    const uint16_t prefixes = in.u16();
    if (prefixes > in.remaining() / 4) throw BadTenant("tenant: more fallback exceptions than bytes");
    for (uint16_t i = 0; i < prefixes; ++i) tenant.fallback_except.push_back(in.string(scope_max_bytes));
    const uint8_t headers = in.u8();
    if (headers > security_headers.size()) throw BadTenant("tenant: more headers than there are");
    for (uint8_t i = 0; i < headers; ++i) {
      TenantHeader header;
      header.name = static_cast<SecurityHeader>(in.u8());
      header.value = in.string(header_value_max_bytes);
      tenant.headers.push_back(std::move(header));
    }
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
