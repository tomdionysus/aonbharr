//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The cluster's administrators as records of one merged space (TODO/2026-12-26-cluster-conformance.md,
// "Administrators"): who may come in by a token, and which issuers are trusted. A token's key is its hash
// and an issuer's is 16 random bytes, so each is an identity, given once and never again.
//
// Two nodes cut off from each other may change and withdraw one record at once, and the withdrawal must
// win whichever was later. So it is a key of its own, written once and never removed: a record beside its
// withdrawal grants nothing, whatever it says, and so does one that cannot be read.

#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "dannan/admin/tokens.h"
#include "dannan/net/codec.h"

namespace aonbharr::node {

inline constexpr std::uint8_t administrator_format = 1;
inline constexpr std::size_t administrator_text_max = 256;  // bytes of a subject, a name, a scope or an issuer's URL
inline constexpr std::size_t administrator_scopes_max = 64;
inline constexpr std::size_t issuer_root_max = 65536;  // bytes of PEM

class BadAdministrator : public std::invalid_argument {
 public:
  using std::invalid_argument::invalid_argument;
};

using IssuerIdentity = std::array<uint8_t, 16>;

struct TrustedIssuer {
  std::string url;       // https
  std::string root_pem;  // what its certificate is checked against; empty: the system's roots

  bool operator==(const TrustedIssuer&) const = default;
};

// The keys of the space begin with one of these.
inline constexpr std::string_view token_prefix = "token/";
inline constexpr std::string_view issuer_prefix = "issuer/";
inline constexpr std::string_view withdrawn_prefix = "withdrawn/";

// "token/<hex>" and "issuer/<hex>". A digest that is not 32 bytes throws BadAdministrator.
std::string token_key(std::span<const uint8_t> digest);
std::string issuer_key(const IssuerIdentity& identity);
// The key whose presence withdraws the record at `key`, one of the two above.
std::string withdrawn_key(const std::string& key);

// The records' values; the token's digest is in its key alone. Encoding what could not be decoded throws
// BadAdministrator, and so does decoding anything but one whole record. The message holds no value.
dannan::net::Bytes encode(const dannan::admin::Token& token);
dannan::net::Bytes encode(const TrustedIssuer& issuer);
dannan::net::Bytes encode_withdrawal();
dannan::admin::Token decode_token(std::span<const uint8_t> digest, std::span<const uint8_t> bytes);
TrustedIssuer decode_issuer(std::span<const uint8_t> bytes);

// The marks of the seed (node/administrators_seed.h): no records, kept for good, their keys never used again.
inline constexpr std::string_view seed_judged_key = "seed/judged";
inline constexpr std::string_view seed_finished_key = "seed/finished";

struct Administrators {
  std::vector<dannan::admin::Token> tokens;
  std::vector<TrustedIssuer> issuers;
  std::vector<std::string> refused;  // keys that grant nothing because they, or their values, cannot be read

  bool none() const { return tokens.empty() && issuers.empty(); }
};

// What the space's entries come to. A withdrawal counts by its key alone: one whose value cannot be read
// still withdraws.
Administrators administrators_of(const std::map<std::string, dannan::net::Bytes>& entries);
// The URLs that withdrawn issuers' records name, of the records that are here and can be read.
std::vector<std::string> withdrawn_issuers(const std::map<std::string, dannan::net::Bytes>& entries);

}  // namespace aonbharr::node
