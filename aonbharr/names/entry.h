//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// A namespace entry, the value of the register a path names in a tenant's space: what the path
// serves (a Dagda object, and a stored gzip representation of it when there is one), how, and who
// put it there. Format 2, in Dannan's wire encoding, laid out in the design note
// TODO/2026-12-07-namespace-and-entries.md. The entry's version is the register's, never stored here.
//
// The bytes come back from the store, outside the process, so decode_entry() is a parser of untrusted
// input: bounded before it reads, refusing every value it does not define, and with exactly one
// encoding for each entry, so encode(decode_entry(bytes)) == bytes for whatever it accepts. encode()
// refuses what decode_entry() would, so nothing writes an entry that could not be read back.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>

#include "dagda/heads/register_map.h"
#include "dannan/net/codec.h"

namespace aonbharr::names {

inline constexpr uint8_t entry_format = 2;
// One value of Dagda's register map. A media type or a principal is as long as nginx takes a
// request line by default.
inline constexpr std::size_t entry_max_bytes = dagda::heads::RegisterMap::value_max_bytes;
inline constexpr std::size_t entry_text_max_bytes = 8192;
// 9999-12-31T23:59:59Z, the last second an HTTP-date can carry (RFC 9110 5.6.7).
inline constexpr int64_t entry_modified_max = 253402300799;

class BadEntry : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// A stored object serving the path: its Dagda id (32 or 48 bytes, by Dagda's layout), its length
// and its SHA-256, checked when it was uploaded.
struct Representation {
  dannan::net::Bytes id;
  uint64_t length = 0;
  std::array<uint8_t, 32> sha256{};

  bool operator==(const Representation&) const = default;
};

enum class Access : uint8_t {
  everyone = 0,
  authorised = 1,  // a token, or a signed URL once Dannan's D7 lands
};

// The Cache-Control a response carries (RFC 9111 5.2.2). An entry may inherit its tenant's;
// inheriting stands alone, with nothing else set.
struct CachePolicy {
  bool inherit = false;
  bool no_store = false;
  bool no_cache = false;
  bool immutable = false;
  std::optional<uint32_t> max_age = std::nullopt;

  bool operator==(const CachePolicy&) const = default;
};

// One upload's own, drawn at random: it tells an upload's record from another's of equal content.
using UploadId = std::array<uint8_t, 16>;

struct Entry {
  Representation content;
  std::string media_type;
  int64_t modified = 0;  // Last-Modified: the upload's acceptance, whole seconds since the epoch
  Access access = Access::everyone;
  CachePolicy cache;
  std::optional<Representation> gzip;  // its id the same width as the content's
  std::string principal;               // who uploaded it
  UploadId upload{};                   // never all zeros

  bool operator==(const Entry&) const = default;
};

// Throws BadEntry for an entry format 2 cannot carry.
dannan::net::Bytes encode(const Entry& entry);
// Throws BadEntry for anything but exactly one format 2 entry of at most entry_max_bytes.
Entry decode_entry(std::span<const uint8_t> bytes);

// The cache policy's wire form, shared with the tenant record: flags, then max-age.
void write_cache(dannan::net::Writer& out, const CachePolicy& cache);
// Throws dannan::net::DecodeError for unknown flags or a combination the policy cannot hold.
CachePolicy read_cache(dannan::net::Reader& in);

}  // namespace aonbharr::names
