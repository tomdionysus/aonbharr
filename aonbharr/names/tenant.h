//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// A tenant's record, the value of its register in the tenants' space: the hosts it serves, its
// upload defaults and bounds, its cache default and index name, the fallback and the security
// headers a single-page app needs, and its own upload keys until Lugh's path scopes (L1) land.
// Format 2, in Dannan's wire encoding, laid out in the design note
// TODO/2026-12-07-namespace-and-entries.md.
//
// As with the entry, decode_tenant() is a parser of untrusted input with one encoding for each
// record (hosts, exceptions, headers and keys in ascending order, without repeats), and encode()
// refuses what it would. Tenant ids and host names are Aonbharr's own grammar, checked here for
// every use.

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

inline constexpr uint8_t tenant_format = 2;
inline constexpr std::size_t tenant_max_bytes = 16384;
inline constexpr std::size_t host_max_bytes = 253;
inline constexpr std::size_t label_max_bytes = 63;
inline constexpr std::size_t index_max_bytes = 255;
inline constexpr std::size_t scope_max_bytes = 1024;
inline constexpr std::size_t header_value_max_bytes = 4096;
// Of all the headers together, each as `name: value` and its line end: a proxy in front holds a
// whole response head in one buffer.
inline constexpr std::size_t headers_max_bytes = 8192;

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

// The headers a tenant may set, by the codes the record gives them, and no others: a free name could
// set what Aonbharr and Dannan answer for themselves (Content-Length, Set-Cookie).
enum class SecurityHeader : uint8_t {
  content_security_policy = 1,
  content_security_policy_report_only = 2,
  content_type_options = 3,
  referrer_policy = 4,
  permissions_policy = 5,
  frame_options = 6,
  strict_transport_security = 7,
  opener_policy = 8,
  embedder_policy = 9,
  resource_policy = 10,
};
inline constexpr std::array security_headers = {
    SecurityHeader::content_security_policy,   SecurityHeader::content_security_policy_report_only,
    SecurityHeader::content_type_options,      SecurityHeader::referrer_policy,
    SecurityHeader::permissions_policy,        SecurityHeader::frame_options,
    SecurityHeader::strict_transport_security, SecurityHeader::opener_policy,
    SecurityHeader::embedder_policy,           SecurityHeader::resource_policy,
};

// The header's field name, empty for a code the record does not define.
std::string_view header_name(SecurityHeader header);

// The value is 1 to header_value_max_bytes of printable ASCII with no space at either end, so it
// carries no line end; what a policy says is the browser's to judge.
struct TenantHeader {
  SecurityHeader name = SecurityHeader::content_security_policy;
  std::string value;

  bool operator==(const TenantHeader&) const = default;
};

struct Tenant {
  std::vector<std::string> hosts;  // ascending, no repeats
  Durability durability = Durability::durable;
  uint64_t entries_max = 0;
  uint64_t upload_max = 0;
  CachePolicy cache;                         // never inherits: it is what entries inherit
  std::string index = "index.html";          // empty: no index rule
  std::string fallback;                      // the file that answers for a path with no entry; empty: none
  std::vector<std::string> fallback_except;  // prefixes it leaves at 404, as scopes; ascending, no repeats, none without a fallback
  std::vector<TenantHeader> headers;         // on every answer of the tenant's; ascending, no repeats
  std::vector<UploadKey> upload_keys;        // ascending by id, no repeats

  bool operator==(const Tenant&) const = default;
};

// Throws BadTenant for a record format 2 cannot carry.
dannan::net::Bytes encode(const Tenant& tenant);
// Throws BadTenant for anything but exactly one format 2 record of at most tenant_max_bytes.
Tenant decode_tenant(std::span<const uint8_t> bytes);

}  // namespace aonbharr::names
