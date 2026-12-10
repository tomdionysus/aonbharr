//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// A tenant's record, the value of its register in the tenants' space: the hosts it serves, its
// upload defaults and bounds, its cache default and index name, and its own upload keys until
// Lugh's path scopes (L1) land. Format 1, in Dannan's wire encoding, laid out in the design note
// TODO/2026-12-07-namespace-and-entries.md.
//
// As with the entry, decode_tenant() is a parser of untrusted input with one encoding for each
// record (hosts and keys in ascending order, without repeats), and encode() refuses what it would.
// Tenant ids and host names are Aonbharr's own grammar, checked here for every use.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/entry.h"
#include "dannan/net/codec.h"

namespace aonbharr::names {

inline constexpr uint8_t tenant_format = 1;
inline constexpr std::size_t tenant_max_bytes = 16384;
inline constexpr std::size_t host_max_bytes = 253;
inline constexpr std::size_t label_max_bytes = 63;
inline constexpr std::size_t index_max_bytes = 255;
inline constexpr std::size_t scope_max_bytes = 1024;

class BadTenant : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// 1 to 63 of `[a-z0-9-]`, neither starting nor ending with `-`: a tenant id, an upload key id, and
// each label of a host name.
bool is_tenant_id(std::string_view id);
// Lower-case labels joined by `.`, at most 253 bytes; a wildcard only as a whole left label
// (`*.example.org`), never alone.
bool is_host(std::string_view host);

// The least durability an upload is acknowledged at (spec 5.2); Aonbharr's own values.
enum class Durability : uint8_t {
  replicated = 1,
  durable = 2,
};

// A key of the tenant's own: the verifier is a keyed hash under the key (serve/upload_key.h), never
// the key; the scope is one path prefix in normal form, matched at segment boundaries.
struct UploadKey {
  std::string id;
  std::array<uint8_t, 32> verifier{};
  std::string scope;

  bool operator==(const UploadKey&) const = default;
};

struct Tenant {
  std::vector<std::string> hosts;  // ascending, no repeats
  Durability durability = Durability::durable;
  uint64_t entries_max = 0;
  uint64_t upload_max = 0;
  CachePolicy cache;                   // never inherits: it is what entries inherit
  std::string index = "index.html";    // empty: no index rule
  std::vector<UploadKey> upload_keys;  // ascending by id, no repeats

  bool operator==(const Tenant&) const = default;
};

// Throws BadTenant for a record format 1 cannot carry.
dannan::net::Bytes encode(const Tenant& tenant);
// Throws BadTenant for anything but exactly one format 1 record of at most tenant_max_bytes.
Tenant decode_tenant(std::span<const uint8_t> bytes);

}  // namespace aonbharr::names
