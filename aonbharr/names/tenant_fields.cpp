//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_fields.h"

#include <algorithm>
#include <span>
#include <utility>

#include "aonbharr/names/path.h"

namespace aonbharr::names {
namespace {

using dannan::net::Bytes;
using dannan::net::Reader;
using dannan::net::Writer;
using Verifier = std::array<uint8_t, 32>;

constexpr std::string_view made_field = "made";
constexpr std::string_view ended_field = "ended";
constexpr std::string_view host_prefix = "host/";
constexpr std::string_view header_prefix = "header/";
constexpr std::string_view upload_key_prefix = "key/";
constexpr std::string_view withdrawn_prefix = "withdrawn/";

template <std::size_t N>
std::string hex(const std::array<uint8_t, N>& bytes) {
  constexpr std::string_view digits = "0123456789abcdef";
  std::string out;
  out.reserve(N * 2);
  for (const uint8_t byte : bytes) {
    out += digits[byte >> 4];
    out += digits[byte & 0x0f];
  }
  return out;
}

// Only the form hex() gives, so one identity has one key.
template <std::size_t N>
std::optional<std::array<uint8_t, N>> unhex(std::string_view text) {
  if (text.size() != N * 2) return std::nullopt;
  const auto value = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
  std::array<uint8_t, N> out{};
  for (std::size_t i = 0; i < N; ++i) {
    const int high = value(text[i * 2]);
    const int low = value(text[i * 2 + 1]);
    if (high < 0 || low < 0) return std::nullopt;
    out[i] = static_cast<uint8_t>(high << 4 | low);
  }
  return out;
}

// A tenant as its entries say it, before upload keys that share an id are told apart.
struct Fields {
  std::string name;
  Tenant record;  // its hosts, headers and upload keys are in the three below
  std::set<std::string> hosts;
  std::map<std::string, std::string> headers;
  std::map<Verifier, UploadKey> upload_keys;
};

Fields fields_of(const NamedTenant& tenant) {
  Fields out{tenant.name, tenant.record, {tenant.record.hosts.begin(), tenant.record.hosts.end()}, {}, {}};
  for (const auto& header : tenant.record.headers) out.headers.emplace(header.name, header.value);
  for (const auto& key : tenant.record.upload_keys) out.upload_keys.emplace(key.verifier, key);
  return out;
}

struct Settled {
  NamedTenant tenant;
  std::vector<UploadKey> doubled;
};

Settled settled(Fields fields) {
  Settled out{{std::move(fields.name), std::move(fields.record)}, {}};
  Tenant& record = out.tenant.record;
  record.hosts.assign(fields.hosts.begin(), fields.hosts.end());
  record.headers.clear();
  for (auto& [name, value] : fields.headers) record.headers.push_back({name, std::move(value)});
  std::map<std::string, UploadKey> by_id;
  for (auto& [verifier, key] : fields.upload_keys)
    if (!by_id.emplace(key.id, key).second) out.doubled.push_back(key);
  record.upload_keys.clear();
  for (auto& [id, key] : by_id) record.upload_keys.push_back(std::move(key));
  return out;
}

void check_name(const std::string& name) {
  if (!is_tenant_id(name)) throw BadTenant("tenant: a name that is not a tenant id");
}

// The settings that are one value each. A field is judged in a record that holds nothing else.
struct Setting {
  std::string_view field;
  void (*write)(Writer&, const NamedTenant&);
  void (*read)(Reader&, NamedTenant&);
};

const Setting settings[] = {
    {"name", [](Writer& out, const NamedTenant& from) { out.string(from.name); },
     [](Reader& in, NamedTenant& to) {
       to.name = in.string(label_max_bytes);
       check_name(to.name);
     }},
    {"durability", [](Writer& out, const NamedTenant& from) { out.u8(static_cast<uint8_t>(from.record.durability)); },
     [](Reader& in, NamedTenant& to) {
       const auto level = durability_of(in.u8());
       if (!level) throw BadTenant("tenant: an unknown durability");
       to.record.durability = *level;
     }},
    {"entries_max", [](Writer& out, const NamedTenant& from) { out.u64(from.record.entries_max); },
     [](Reader& in, NamedTenant& to) { to.record.entries_max = in.u64(); }},
    {"upload_max", [](Writer& out, const NamedTenant& from) { out.u64(from.record.upload_max); },
     [](Reader& in, NamedTenant& to) { to.record.upload_max = in.u64(); }},
    {"cache", [](Writer& out, const NamedTenant& from) { write_cache(out, from.record.cache); },
     [](Reader& in, NamedTenant& to) { to.record.cache = read_cache(in); }},
    {"index", [](Writer& out, const NamedTenant& from) { out.string(from.record.index); },
     [](Reader& in, NamedTenant& to) { to.record.index = in.string(path_max_bytes); }},
    // With its exceptions, which are nothing without it.
    {"fallback",
     [](Writer& out, const NamedTenant& from) {
       out.string(from.record.fallback);
       out.u16(static_cast<uint16_t>(from.record.fallback_except.size()));
       for (const auto& prefix : from.record.fallback_except) out.string(prefix);
     },
     [](Reader& in, NamedTenant& to) {
       to.record.fallback = in.string(path_max_bytes);
       to.record.fallback_except.clear();
       const uint16_t prefixes = in.u16();
       if (prefixes > in.remaining() / 4) throw BadTenant("tenant: more fallback exceptions than bytes");
       for (uint16_t i = 0; i < prefixes; ++i) to.record.fallback_except.push_back(in.string(path_max_bytes));
     }},
};

Bytes written(const Setting& setting, const NamedTenant& from) {
  Writer out;
  out.u8(tenant_field_format);
  setting.write(out, from);
  return out.take();
}

template <typename Read>
auto whole(std::span<const uint8_t> bytes, const Read& read) {
  try {
    Reader in(bytes);
    if (in.u8() != tenant_field_format) throw BadTenant("tenant: a field of an unknown format");
    auto out = read(in);
    in.finish();
    return out;
  } catch (const dannan::net::DecodeError& error) {
    throw BadTenant(std::string("tenant: ") + error.what());
  }
}

// A host or a header taken away is a value that says so: the first record may hold it.
bool read_present(Reader& in) {
  const uint8_t flag = in.u8();
  if (flag > 1) throw BadTenant("tenant: a field that is neither there nor taken away");
  return flag == 1;
}

Bytes mark() { return {tenant_field_format}; }

Bytes host_value(bool present) { return {tenant_field_format, static_cast<uint8_t>(present ? 1 : 0)}; }

Bytes header_value(const std::optional<std::string>& value) {
  Writer out;
  out.u8(tenant_field_format);
  out.u8(value ? 1 : 0);
  if (value) out.string(*value);
  return out.take();
}

Bytes upload_key_value(const UploadKey& key) {
  Writer out;
  out.u8(tenant_field_format);
  out.string(key.id);
  out.string(key.scope);
  return out.take();
}

NamedTenant read_made(std::span<const uint8_t> bytes) {
  auto out = whole(bytes, [](Reader& in) {
    NamedTenant tenant;
    tenant.name = in.string(label_max_bytes);
    tenant.record = decode_tenant(in.view_bytes(tenant_max_bytes));
    return tenant;
  });
  check_name(out.name);
  return out;
}

// Puts one change over what is there. Throws BadTenant for a key or a value that is not one.
void apply(Fields& to, std::string_view field, std::span<const uint8_t> value) {
  if (field.starts_with(host_prefix)) {
    const std::string host(field.substr(host_prefix.size()));
    if (!is_host(host)) throw BadTenant("tenant: a host name outside the grammar");
    if (whole(value, read_present))
      to.hosts.insert(host);
    else
      to.hosts.erase(host);
    return;
  }
  if (field.starts_with(header_prefix)) {
    const std::string name(field.substr(header_prefix.size()));
    const auto set = whole(value, [](Reader& in) { return read_present(in) ? std::optional(in.string(tenant_max_bytes)) : std::optional<std::string>(); });
    if (!is_tenant_header_name(name)) throw BadTenant("tenant: a header name outside the grammar, or one HTTP answers for");
    to.headers.erase(name);
    if (!set) return;
    Tenant alone;
    alone.headers = {{name, *set}};
    (void)encode(alone);
    to.headers.emplace(name, *set);
    return;
  }
  if (field.starts_with(upload_key_prefix)) {
    const auto verifier = unhex<32>(field.substr(upload_key_prefix.size()));
    if (!verifier) throw BadTenant("tenant: an upload key without its verifier");
    auto key = whole(value, [](Reader& in) {
      UploadKey out;
      out.id = in.string(label_max_bytes);
      out.scope = in.string(path_max_bytes);
      return out;
    });
    key.verifier = *verifier;
    Tenant alone;
    alone.upload_keys = {key};
    (void)encode(alone);
    to.upload_keys.insert_or_assign(*verifier, std::move(key));
    return;
  }
  for (const auto& setting : settings) {
    if (field != setting.field) continue;
    const auto alone = whole(value, [&setting](Reader& in) {
      NamedTenant out;
      setting.read(in, out);
      return out;
    });
    (void)encode(alone.record);
    Reader in(value);
    (void)in.u8();
    NamedTenant over{std::move(to.name), std::move(to.record)};
    setting.read(in, over);
    to.name = std::move(over.name);
    to.record = std::move(over.record);
    return;
  }
  throw BadTenant("tenant: an unknown field");
}

struct Held {
  std::optional<Fields> fields;  // none: what it was made as is not here, or cannot be read
  std::set<Verifier> withdrawn;
  std::vector<std::string> unreadable;
  bool made = false;
  bool ended = false;
};

// `entries` by field, all of one tenant.
Held held_of(const std::map<std::string_view, const Bytes*>& entries, const std::string& prefix) {
  Held out;
  out.ended = entries.contains(ended_field);
  if (out.ended) return out;
  if (const auto made = entries.find(made_field); made != entries.end()) {
    out.made = true;
    try {
      out.fields = fields_of(read_made(*made->second));
    } catch (const BadTenant&) {
      out.unreadable.push_back(prefix + std::string(made_field));
    }
  }
  Fields unmade;
  Fields& fields = out.fields ? *out.fields : unmade;
  for (const auto& [field, value] : entries) {
    if (field == made_field) continue;
    if (field.starts_with(withdrawn_prefix)) {
      if (const auto verifier = unhex<32>(field.substr(withdrawn_prefix.size())))
        out.withdrawn.insert(*verifier);
      else
        out.unreadable.push_back(prefix + std::string(field));
      continue;
    }
    try {
      apply(fields, field, *value);
    } catch (const BadTenant&) {
      out.unreadable.push_back(prefix + std::string(field));
    }
  }
  for (const auto& verifier : out.withdrawn) fields.upload_keys.erase(verifier);
  return out;
}

std::string prefix_of(const TenantIdentity& identity) { return identity_text(identity) + "/"; }

}  // namespace

std::string identity_text(const TenantIdentity& identity) { return hex(identity); }

std::optional<TenantIdentity> identity_named(std::string_view text) { return unhex<16>(text); }

TenantsHeld tenants_of(const TenantEntries& entries) {
  TenantsHeld out;
  std::map<TenantIdentity, std::map<std::string_view, const Bytes*>> by_tenant;
  for (const auto& [key, value] : entries) {
    const std::string_view text = key;
    const std::size_t slash = text.find('/');
    const auto identity = slash == std::string_view::npos ? std::nullopt : identity_named(text.substr(0, slash));
    if (identity)
      by_tenant[*identity].emplace(text.substr(slash + 1), &value);
    else
      out.strays.push_back(key);
  }
  for (const auto& [identity, fields] : by_tenant) {
    auto held = held_of(fields, prefix_of(identity));
    if (held.ended) {
      out.ended.insert(identity);
    } else if (!held.unreadable.empty()) {
      out.unreadable.emplace(identity, std::move(held.unreadable));
    } else if (!held.made) {
      out.arriving.insert(identity);
    } else {
      auto one = settled(std::move(*held.fields));
      for (const auto& key : one.doubled) out.doubled[identity].push_back(key.id);
      out.tenants.emplace(identity, std::move(one.tenant));
    }
  }
  return out;
}

TenantEntries make_tenant(const TenantIdentity& identity, const NamedTenant& wanted) {
  check_name(wanted.name);
  Writer out;
  out.u8(tenant_field_format);
  out.string(wanted.name);
  out.bytes(encode(wanted.record));
  return {{prefix_of(identity) + std::string(made_field), out.take()}};
}

TenantEntries change_tenant(const TenantIdentity& identity, const TenantEntries& entries, const NamedTenant& wanted) {
  check_name(wanted.name);
  (void)encode(wanted.record);
  const std::string prefix = prefix_of(identity);
  std::map<std::string_view, const Bytes*> own;
  for (auto entry = entries.lower_bound(prefix); entry != entries.end() && entry->first.starts_with(prefix); ++entry)
    own.emplace(std::string_view(entry->first).substr(prefix.size()), &entry->second);
  const auto held = held_of(own, prefix);
  if (!held.fields || !held.unreadable.empty()) throw BadTenant("tenant: not held whole");

  TenantEntries out;
  const auto put = [&](std::string field, Bytes value) { out.emplace(prefix + std::move(field), std::move(value)); };
  const Fields before = *held.fields;
  const Fields after = fields_of(wanted);
  const NamedTenant standing{before.name, before.record};
  for (const auto& setting : settings)
    if (auto value = written(setting, wanted); value != written(setting, standing)) put(std::string(setting.field), std::move(value));

  for (const auto& host : after.hosts)
    if (!before.hosts.contains(host)) put(std::string(host_prefix) + host, host_value(true));
  for (const auto& host : before.hosts)
    if (!after.hosts.contains(host)) put(std::string(host_prefix) + host, host_value(false));

  for (const auto& [name, value] : after.headers)
    if (const auto was = before.headers.find(name); was == before.headers.end() || was->second != value)
      put(std::string(header_prefix) + name, header_value(value));
  for (const auto& [name, value] : before.headers)
    if (!after.headers.contains(name)) put(std::string(header_prefix) + name, header_value(std::nullopt));

  for (const auto& [verifier, key] : after.upload_keys) {
    if (held.withdrawn.contains(verifier)) throw BadTenant("tenant: an upload key that was withdrawn");
    if (const auto was = before.upload_keys.find(verifier); was == before.upload_keys.end() || was->second != key)
      put(std::string(upload_key_prefix) + hex(verifier), upload_key_value(key));
  }
  // One left out for its id was not shown to whoever asks, so it goes only with the one that was.
  const auto doubled = settled(before).doubled;
  const auto shown = [&](const UploadKey& key) { return std::find(doubled.begin(), doubled.end(), key) == doubled.end(); };
  std::set<std::string> kept;
  for (const auto& [verifier, key] : before.upload_keys)
    if (const auto stays = after.upload_keys.find(verifier); shown(key) && stays != after.upload_keys.end() && stays->second == key) kept.insert(key.id);
  for (const auto& [verifier, key] : before.upload_keys)
    if (!after.upload_keys.contains(verifier) && (shown(key) || !kept.contains(key.id))) put(std::string(withdrawn_prefix) + hex(verifier), mark());
  return out;
}

TenantEntries end_tenant(const TenantIdentity& identity) { return {{prefix_of(identity) + std::string(ended_field), mark()}}; }

}  // namespace aonbharr::names
