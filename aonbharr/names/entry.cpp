//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/entry.h"

#include <string_view>

namespace aonbharr::names {
namespace {

inline constexpr uint8_t kind_object = 1;

inline constexpr uint8_t cache_inherit = 0x01;
inline constexpr uint8_t cache_no_store = 0x02;
inline constexpr uint8_t cache_no_cache = 0x04;
inline constexpr uint8_t cache_immutable = 0x08;
inline constexpr uint8_t cache_max_age = 0x10;
inline constexpr uint8_t cache_known = 0x1f;

// The width of a Dagda object id: SHA-256 today, SHA-384 in its next layout.
bool id_width(std::size_t size) { return size == 32 || size == 48; }

// What may stand in a header field value (RFC 9110 5.5), so a stored value can never end a header.
bool field_text(std::string_view value, bool spaces) {
  if (value.empty() || value.size() > entry_max_bytes) return false;
  for (const char c : value) {
    const auto byte = static_cast<unsigned char>(c);
    if (byte >= 0x21 && byte <= 0x7e) continue;
    if (spaces && (byte == ' ' || byte == '\t')) continue;
    return false;
  }
  return true;
}

// Every rule format 2 sets on an entry's values; the decoder checks the same after reading.
void check(const Entry& entry) {
  if (!id_width(entry.content.id.size())) throw BadEntry("entry: a content id of neither 32 nor 48 bytes");
  if (!field_text(entry.media_type, true)) throw BadEntry("entry: a media type that is empty, too long, or not field text");
  if (entry.modified < 0 || entry.modified > entry_modified_max) throw BadEntry("entry: modified outside what an HTTP-date carries");
  if (entry.access != Access::everyone && entry.access != Access::authorised) throw BadEntry("entry: an unknown access");
  const CachePolicy& cache = entry.cache;
  if (cache.inherit && (cache.no_store || cache.no_cache || cache.immutable || cache.max_age)) throw BadEntry("entry: a cache policy that inherits and sets");
  if (entry.gzip && entry.gzip->id.size() != entry.content.id.size()) throw BadEntry("entry: a gzip id of another width than the content's");
  if (!field_text(entry.principal, false)) throw BadEntry("entry: a principal that is empty, too long, or not visible text");
  if (entry.upload == UploadId{}) throw BadEntry("entry: no upload id");
}

void write_representation(dannan::net::Writer& out, const Representation& representation) {
  out.bytes(representation.id);
  out.u64(representation.length);
  out.fixed(representation.sha256);
}

Representation read_representation(dannan::net::Reader& in) {
  Representation representation;
  representation.id = in.bytes(48);
  representation.length = in.u64();
  representation.sha256 = in.fixed<32>();
  return representation;
}

}  // namespace

void write_cache(dannan::net::Writer& out, const CachePolicy& cache) {
  uint8_t flags = 0;
  if (cache.inherit) flags |= cache_inherit;
  if (cache.no_store) flags |= cache_no_store;
  if (cache.no_cache) flags |= cache_no_cache;
  if (cache.immutable) flags |= cache_immutable;
  if (cache.max_age) flags |= cache_max_age;
  out.u8(flags);
  out.u32(cache.max_age.value_or(0));
}

CachePolicy read_cache(dannan::net::Reader& in) {
  const uint8_t flags = in.u8();
  const uint32_t max_age = in.u32();
  if ((flags & ~cache_known) != 0) throw dannan::net::DecodeError("cache: an unknown flag");
  if ((flags & cache_inherit) != 0 && flags != cache_inherit) throw dannan::net::DecodeError("cache: inherits and sets");
  if ((flags & cache_max_age) == 0 && max_age != 0) throw dannan::net::DecodeError("cache: a max-age without its flag");
  CachePolicy cache;
  cache.inherit = (flags & cache_inherit) != 0;
  cache.no_store = (flags & cache_no_store) != 0;
  cache.no_cache = (flags & cache_no_cache) != 0;
  cache.immutable = (flags & cache_immutable) != 0;
  if ((flags & cache_max_age) != 0) cache.max_age = max_age;
  return cache;
}

dannan::net::Bytes encode(const Entry& entry) {
  check(entry);
  dannan::net::Writer out;
  out.u8(entry_format);
  out.u8(kind_object);
  write_representation(out, entry.content);
  out.string(entry.media_type);
  out.i64(entry.modified);
  out.u8(static_cast<uint8_t>(entry.access));
  write_cache(out, entry.cache);
  out.u8(entry.gzip ? 1 : 0);
  if (entry.gzip) write_representation(out, *entry.gzip);
  out.string(entry.principal);
  out.fixed(entry.upload);
  auto bytes = out.take();
  if (bytes.size() > entry_max_bytes) throw BadEntry("entry: past the bound");
  return bytes;
}

Entry decode_entry(std::span<const uint8_t> bytes) {
  if (bytes.size() > entry_max_bytes) throw BadEntry("entry: past the bound");
  Entry entry;
  try {
    dannan::net::Reader in(bytes);
    if (in.u8() != entry_format) throw BadEntry("entry: an unknown format");
    if (in.u8() != kind_object) throw BadEntry("entry: an unknown kind");
    entry.content = read_representation(in);
    entry.media_type = in.string(entry_max_bytes);
    entry.modified = in.i64();
    const uint8_t access = in.u8();
    if (access > static_cast<uint8_t>(Access::authorised)) throw BadEntry("entry: an unknown access");
    entry.access = static_cast<Access>(access);
    entry.cache = read_cache(in);
    const uint8_t gzip = in.u8();
    if (gzip > 1) throw BadEntry("entry: an unknown gzip marker");
    if (gzip == 1) entry.gzip = read_representation(in);
    entry.principal = in.string(entry_max_bytes);
    entry.upload = in.fixed<16>();
    in.finish();
  } catch (const dannan::net::DecodeError& error) {
    throw BadEntry(std::string("entry: ") + error.what());
  }
  check(entry);
  return entry;
}

}  // namespace aonbharr::names
