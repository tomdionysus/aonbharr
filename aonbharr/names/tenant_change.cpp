//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_change.h"

#include <algorithm>
#include <utility>

#include "aonbharr/names/path.h"

namespace aonbharr::names {
namespace {

constexpr uint8_t field_fallback = 1;
constexpr uint8_t field_fallback_except = 2;
constexpr uint8_t field_cache = 3;
constexpr uint8_t field_base = 4;
constexpr uint8_t field_hosts = 5;
constexpr uint8_t field_durability = 6;
constexpr uint8_t field_entries_max = 7;
constexpr uint8_t field_upload_max = 8;
constexpr uint8_t field_index = 9;
constexpr uint8_t field_headers = 16;

// Of what the change asks: its base asks nothing.
std::size_t field_count(const TenantChange& change) {
  return (change.fallback ? 1u : 0u) + (change.fallback_except ? 1u : 0u) + (change.cache ? 1u : 0u) + (change.hosts ? 1u : 0u) +
         (change.durability ? 1u : 0u) + (change.entries_max ? 1u : 0u) + (change.upload_max ? 1u : 0u) + (change.index ? 1u : 0u) +
         (change.headers.empty() ? 0u : 1u);
}

std::string held_value(const Tenant& tenant, const std::string& name) {
  for (const auto& header : tenant.headers) {
    if (header.name == name) return header.value;
  }
  return {};
}

// The names of the change's fields that `is` picks, given what reads the field from a tenant.
template <class Is>
std::string field_names(const TenantChange& change, Is is) {
  std::string out;
  const auto add = [&](std::string_view name, const auto& part) {
    if (is(part)) out += (out.empty() ? "" : ", ") + std::string(name);
  };
  if (change.fallback) add("fallback", [](const Tenant& tenant) { return tenant.fallback; });
  if (change.fallback_except) add("fallback_except", [](const Tenant& tenant) { return tenant.fallback_except; });
  if (change.cache) add("cache", [](const Tenant& tenant) { return tenant.cache; });
  if (change.hosts) add("hosts", [](const Tenant& tenant) { return tenant.hosts; });
  if (change.durability) add("durability", [](const Tenant& tenant) { return tenant.durability; });
  if (change.entries_max) add("entries_max", [](const Tenant& tenant) { return tenant.entries_max; });
  if (change.upload_max) add("upload_max", [](const Tenant& tenant) { return tenant.upload_max; });
  if (change.index) add("index", [](const Tenant& tenant) { return tenant.index; });
  for (const auto& header : change.headers) {
    add(header.name, [name = header.name](const Tenant& tenant) { return held_value(tenant, name); });
  }
  return out;
}

void check(const TenantChange& change) {
  if (change.left < 0) throw BadTenant("tenant change: left before the epoch");
  if (field_count(change) == 0) throw BadTenant("tenant change: a change of nothing");
  for (std::size_t i = 0; i < change.headers.size(); ++i) {
    if (!is_tenant_header_name(change.headers[i].name)) throw BadTenant("tenant change: a header name outside the grammar, or one HTTP answers for");
    if (i > 0 && change.headers[i - 1].name >= change.headers[i].name) throw BadTenant("tenant change: headers out of order or repeated");
  }
  // The record's own rules, on a tenant that has nothing but what the exceptions need.
  Tenant standing;
  if (!change.fallback) standing.fallback = "/fallback";
  (void)encode(applied(change, std::move(standing)));
}

void read_field(dannan::net::Reader& in, uint8_t field, TenantChange& change) {
  if (field == field_fallback) {
    change.fallback = in.string(path_max_bytes);
  } else if (field == field_fallback_except) {
    const uint16_t prefixes = in.u16();
    if (prefixes > in.remaining() / 4) throw BadTenant("tenant change: more fallback exceptions than bytes");
    auto& except = change.fallback_except.emplace();
    for (uint16_t i = 0; i < prefixes; ++i) except.push_back(in.string(path_max_bytes));
  } else if (field == field_cache) {
    change.cache = read_cache(in);
  } else if (field == field_base) {
    auto& base = change.base.emplace();
    base.stamp = in.u64();
    base.node.bytes = in.fixed<16>();
  } else if (field == field_hosts) {
    const uint16_t hosts = in.u16();
    // Each host takes at least its length.
    if (hosts > in.remaining() / 4) throw BadTenant("tenant change: more hosts than bytes");
    auto& held = change.hosts.emplace();
    for (uint16_t i = 0; i < hosts; ++i) held.push_back(in.string(host_max_bytes));
  } else if (field == field_durability) {
    const auto durability = durability_of(in.u8());
    if (!durability) throw BadTenant("tenant change: an unknown durability");
    change.durability = *durability;
  } else if (field == field_entries_max) {
    change.entries_max = in.u64();
  } else if (field == field_upload_max) {
    change.upload_max = in.u64();
  } else if (field == field_index) {
    change.index = in.string(path_max_bytes);
  } else if (field == field_headers) {
    const uint16_t headers = in.u16();
    if (headers == 0) throw BadTenant("tenant change: a headers field of none");
    // Each header takes at least its two lengths.
    if (headers > in.remaining() / 8) throw BadTenant("tenant change: more headers than bytes");
    for (uint16_t i = 0; i < headers; ++i) {
      TenantHeader header;
      header.name = in.string(tenant_change_max_bytes);
      header.value = in.string(tenant_change_max_bytes);
      change.headers.push_back(std::move(header));
    }
  } else {
    throw BadTenant("tenant change: an unknown field");
  }
}

}  // namespace

dannan::net::Bytes encode(const TenantChange& change) {
  check(change);
  dannan::net::Writer out;
  out.u8(tenant_change_format);
  out.i64(change.left);
  out.u8(static_cast<uint8_t>(field_count(change) + (change.base ? 1 : 0)));  // check() allows each field once
  if (change.fallback) {
    out.u8(field_fallback);
    out.string(*change.fallback);
  }
  if (change.fallback_except) {
    out.u8(field_fallback_except);
    out.u16(static_cast<uint16_t>(change.fallback_except->size()));  // check() has encoded as many
    for (const auto& prefix : *change.fallback_except) out.string(prefix);
  }
  if (change.cache) {
    out.u8(field_cache);
    write_cache(out, *change.cache);
  }
  if (change.base) {
    out.u8(field_base);
    out.u64(change.base->stamp);
    out.fixed(change.base->node.bytes);
  }
  if (change.hosts) {
    if (change.hosts->size() > UINT16_MAX) throw BadTenant("tenant change: past the bound");
    out.u8(field_hosts);
    out.u16(static_cast<uint16_t>(change.hosts->size()));
    for (const auto& host : *change.hosts) out.string(host);
  }
  if (change.durability) {
    out.u8(field_durability);
    out.u8(static_cast<uint8_t>(*change.durability));
  }
  if (change.entries_max) {
    out.u8(field_entries_max);
    out.u64(*change.entries_max);
  }
  if (change.upload_max) {
    out.u8(field_upload_max);
    out.u64(*change.upload_max);
  }
  if (change.index) {
    out.u8(field_index);
    out.string(*change.index);
  }
  if (!change.headers.empty()) {
    if (change.headers.size() > UINT16_MAX) throw BadTenant("tenant change: past the bound");
    out.u8(field_headers);
    out.u16(static_cast<uint16_t>(change.headers.size()));
    for (const auto& header : change.headers) {
      out.string(header.name);
      out.string(header.value);
    }
  }
  if (out.data().size() > tenant_change_max_bytes) throw BadTenant("tenant change: past the bound");
  return out.take();
}

TenantChange decode_tenant_change(std::span<const uint8_t> bytes) {
  if (bytes.size() > tenant_change_max_bytes) throw BadTenant("tenant change: past the bound");
  TenantChange change;
  try {
    dannan::net::Reader in(bytes);
    if (in.u8() != tenant_change_format) throw BadTenant("tenant change: an unknown format");
    change.left = in.i64();
    const uint8_t fields = in.u8();
    uint8_t before = 0;
    for (uint8_t i = 0; i < fields; ++i) {
      const uint8_t field = in.u8();
      if (field <= before) throw BadTenant("tenant change: fields out of order or repeated");
      read_field(in, field, change);
      before = field;
    }
    in.finish();
  } catch (const dannan::net::DecodeError& error) {
    throw BadTenant(std::string("tenant change: ") + error.what());
  }
  check(change);
  return change;
}

Tenant applied(const TenantChange& change, Tenant tenant) {
  if (change.fallback) {
    tenant.fallback = *change.fallback;
    if (tenant.fallback.empty()) tenant.fallback_except.clear();
  }
  if (change.fallback_except) tenant.fallback_except = *change.fallback_except;
  if (change.cache) tenant.cache = *change.cache;
  if (change.hosts) tenant.hosts = *change.hosts;
  if (change.durability) tenant.durability = *change.durability;
  if (change.entries_max) tenant.entries_max = *change.entries_max;
  if (change.upload_max) tenant.upload_max = *change.upload_max;
  if (change.index) tenant.index = *change.index;
  for (const auto& header : change.headers) {
    const auto at = std::lower_bound(tenant.headers.begin(), tenant.headers.end(), header.name,
                                     [](const TenantHeader& held, const std::string& name) { return held.name < name; });
    const bool held = at != tenant.headers.end() && at->name == header.name;
    if (header.value.empty()) {
      if (held) tenant.headers.erase(at);
    } else if (held) {
      at->value = header.value;
    } else {
      tenant.headers.insert(at, header);
    }
  }
  return tenant;
}

TenantChange whole_settings(const Tenant& wanted, const Tenant& held) {
  TenantChange change;
  change.fallback = wanted.fallback;
  change.fallback_except = wanted.fallback_except;
  change.cache = wanted.cache;
  change.hosts = wanted.hosts;
  change.durability = wanted.durability;
  change.entries_max = wanted.entries_max;
  change.upload_max = wanted.upload_max;
  change.index = wanted.index;
  change.headers = wanted.headers;
  for (const auto& header : held.headers) {
    const bool given = std::any_of(wanted.headers.begin(), wanted.headers.end(), [&](const TenantHeader& one) { return one.name == header.name; });
    if (!given) change.headers.push_back(TenantHeader{header.name, ""});
  }
  std::sort(change.headers.begin(), change.headers.end(), [](const TenantHeader& a, const TenantHeader& b) { return a.name < b.name; });
  return change;
}

TenantChange held_fields(const TenantChange& change, const Tenant& tenant) {
  TenantChange held;
  if (change.fallback) held.fallback = tenant.fallback;
  if (change.fallback_except || (change.fallback && change.fallback->empty())) held.fallback_except = tenant.fallback_except;
  if (change.cache) held.cache = tenant.cache;
  if (change.hosts) held.hosts = tenant.hosts;
  if (change.durability) held.durability = tenant.durability;
  if (change.entries_max) held.entries_max = tenant.entries_max;
  if (change.upload_max) held.upload_max = tenant.upload_max;
  if (change.index) held.index = tenant.index;
  for (const auto& header : change.headers) held.headers.push_back({header.name, held_value(tenant, header.name)});
  return held;
}

std::string changed_fields(const TenantChange& change) {
  return field_names(change, [](const auto&) { return true; });
}

std::string unmet_fields(const TenantChange& change, const Tenant& tenant) {
  const Tenant made = applied(change, tenant);
  return field_names(change, [&](const auto& part) { return part(made) != part(tenant); });
}

std::string_view changed_tenant(std::string_view file_name) {
  if (!file_name.ends_with(tenant_change_suffix)) return {};
  file_name.remove_suffix(tenant_change_suffix.size());
  return is_tenant_id(file_name) ? file_name : std::string_view();
}

}  // namespace aonbharr::names
