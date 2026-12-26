//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// A tenant's record, the value of its register in the tenants' space: the hosts it serves, its
// upload defaults and bounds, its cache default and index name, the fallback a single-page app
// needs, the response headers it adds by name, and its own upload keys until Lugh's path scopes (L1)
// land. Format 3, in Dannan's wire encoding, laid out in the design note
// TODO/2026-12-07-namespace-and-entries.md.
//
// As with the entry, decode_tenant() is a parser of untrusted input with one encoding for each
// record (hosts, exceptions, headers and keys in ascending order, without repeats), and encode()
// refuses what it would. Tenant ids and host names are Aonbharr's own grammar, checked here for
// every use.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/entry.h"
#include "dagda/heads/register_map.h"
#include "dannan/net/codec.h"

namespace aonbharr::names {

inline constexpr uint8_t tenant_format = 3;
// The record is one value of Dagda's register map, and has no bound of its own: an index, an
// exception or a scope is bounded as a path is, and the headers only by the record, as nginx bounds
// none of add_header's.
inline constexpr std::size_t tenant_max_bytes = dagda::heads::RegisterMap::value_max_bytes;
inline constexpr std::size_t host_max_bytes = 253;
inline constexpr std::size_t label_max_bytes = 63;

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

// The least durability an upload is acknowledged at (spec 5.2); Aonbharr's own values, by the stack's names. At
// `replicated` and `durable` a majority of the file's replication set has it on disk, members that are away counted;
// `durable` waits for every member of the set still counted as live besides, so one that has just stopped has its
// uploads answered 503 until it is counted gone. At `persisted` one disk has it, and the loss of that disk before
// the others have copied it loses the file: the tenant's to choose, never the default.
enum class Durability : uint8_t {
  replicated = 1,
  durable = 2,
  persisted = 3,
};

// Its name in the settings, the admin API and the answers.
std::string_view durability_name(Durability level);
// Nothing for any other name, or any other value.
std::optional<Durability> durability_named(std::string_view name);
std::optional<Durability> durability_of(uint8_t value);

// A key of the tenant's own: the verifier is a keyed hash under the key (serve/upload_key.h), never
// the key; the scope is one path prefix in normal form, matched at segment boundaries.
struct UploadKey {
  std::string id;
  std::array<uint8_t, 32> verifier{};
  std::string scope;

  bool operator==(const UploadKey&) const = default;
};

// The security headers a single-page app needs; each has its own setting. A tenant may set any other
// name is_tenant_header_name() allows.
inline constexpr std::array<std::string_view, 10> security_headers = {
    "content-security-policy",      "content-security-policy-report-only",
    "x-content-type-options",       "referrer-policy",
    "permissions-policy",           "x-frame-options",
    "strict-transport-security",    "cross-origin-opener-policy",
    "cross-origin-embedder-policy", "cross-origin-resource-policy",
};

// An RFC 9110 5.1 token in lower case, not empty, and none that HTTP, Aonbharr or
// Dannan answer for (framing, representation metadata, validators, caching, redirection,
// authentication, cookies, digests, Alt-Svc, CORS): the list is the design note's.
bool is_tenant_header_name(std::string_view name);

// A response header by name. The value is at least one byte of printable ASCII with no space
// at either end, so it carries no line end; what a policy says is the browser's to judge.
struct TenantHeader {
  std::string name;
  std::string value;

  bool operator==(const TenantHeader&) const = default;
};

struct Tenant {
  std::vector<std::string> hosts;  // ascending, no repeats
  Durability durability = Durability::replicated;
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

// Throws BadTenant for a record format 3 cannot carry.
dannan::net::Bytes encode(const Tenant& tenant);
// Throws BadTenant for anything but exactly one format 3 record of at most tenant_max_bytes.
Tenant decode_tenant(std::span<const uint8_t> bytes);

}  // namespace aonbharr::names
