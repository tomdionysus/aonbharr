//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/node/administrators.h"

#include <algorithm>
#include <optional>
#include <string_view>

namespace aonbharr::node {
namespace {

using dannan::net::Bytes;

constexpr std::string_view token_prefix = "token/";
constexpr std::string_view issuer_prefix = "issuer/";
constexpr std::string_view withdrawn_prefix = "withdrawn/";
constexpr std::size_t digest_bytes = 32;

std::string hex(std::span<const uint8_t> bytes) {
  constexpr std::string_view digits = "0123456789abcdef";
  std::string out;
  for (const auto byte : bytes) {
    out += digits[byte >> 4];
    out += digits[byte & 15];
  }
  return out;
}

// Only the form hex() gives, so one identity has one key.
std::optional<Bytes> unhex(std::string_view text, std::size_t bytes) {
  if (text.size() != bytes * 2) return std::nullopt;
  const auto value = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
  Bytes out;
  for (std::size_t i = 0; i < text.size(); i += 2) {
    const int high = value(text[i]);
    const int low = value(text[i + 1]);
    if (high < 0 || low < 0) return std::nullopt;
    out.push_back(static_cast<uint8_t>(high << 4 | low));
  }
  return out;
}

bool is_text(const std::string& text) {
  return !text.empty() && text.size() <= administrator_text_max &&
         std::none_of(text.begin(), text.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == 0x7f; });
}

void check(const dannan::admin::Token& token) {
  if (!is_text(token.subject)) throw BadAdministrator("administrator: a subject that is empty, too long or not text");
  if (token.name && !is_text(*token.name)) throw BadAdministrator("administrator: a name that is empty, too long or not text");
  if (token.scopes.size() > administrator_scopes_max) throw BadAdministrator("administrator: too many scopes");
  for (const auto& scope : token.scopes)
    if (!is_text(scope)) throw BadAdministrator("administrator: a scope that is empty, too long or not text");
}

void check(const TrustedIssuer& issuer) {
  if (!is_text(issuer.url) || !issuer.url.starts_with("https://")) throw BadAdministrator("administrator: an issuer that is not an https URL");
  if (issuer.root_pem.size() > issuer_root_max) throw BadAdministrator("administrator: an issuer's root past the bound");
}

template <typename Read>
auto whole(std::span<const uint8_t> bytes, const Read& read) {
  try {
    dannan::net::Reader in(bytes);
    if (in.u8() != administrator_format) throw BadAdministrator("administrator: an unknown format");
    auto out = read(in);
    in.finish();
    check(out);
    return out;
  } catch (const dannan::net::DecodeError& error) {
    throw BadAdministrator(std::string("administrator: ") + error.what());
  }
}

}  // namespace

std::string token_key(std::span<const uint8_t> digest) {
  if (digest.size() != digest_bytes) throw BadAdministrator("administrator: a token's hash that is not 32 bytes");
  return std::string(token_prefix) + hex(digest);
}

std::string issuer_key(const IssuerIdentity& identity) { return std::string(issuer_prefix) + hex(identity); }

std::string withdrawn_key(const std::string& key) { return std::string(withdrawn_prefix) + key; }

Bytes encode(const dannan::admin::Token& token) {
  check(token);
  dannan::net::Writer out;
  out.u8(administrator_format);
  out.string(token.subject);
  out.string(token.name.value_or(std::string()));
  out.u16(static_cast<uint16_t>(token.scopes.size()));
  for (const auto& scope : token.scopes) out.string(scope);
  return out.take();
}

Bytes encode(const TrustedIssuer& issuer) {
  check(issuer);
  dannan::net::Writer out;
  out.u8(administrator_format);
  out.string(issuer.url);
  out.string(issuer.root_pem);
  return out.take();
}

Bytes encode_withdrawal() { return {administrator_format}; }

dannan::admin::Token decode_token(std::span<const uint8_t> digest, std::span<const uint8_t> bytes) {
  if (digest.size() != digest_bytes) throw BadAdministrator("administrator: a token's hash that is not 32 bytes");
  auto token = whole(bytes, [](dannan::net::Reader& in) {
    dannan::admin::Token out;
    out.subject = in.string(administrator_text_max);
    if (auto name = in.string(administrator_text_max); !name.empty()) out.name = std::move(name);
    const uint16_t scopes = in.u16();
    if (scopes > administrator_scopes_max) throw BadAdministrator("administrator: too many scopes");
    for (uint16_t i = 0; i < scopes; ++i) out.scopes.push_back(in.string(administrator_text_max));
    return out;
  });
  token.digest.assign(digest.begin(), digest.end());
  return token;
}

TrustedIssuer decode_issuer(std::span<const uint8_t> bytes) {
  return whole(bytes, [](dannan::net::Reader& in) {
    TrustedIssuer out;
    out.url = in.string(administrator_text_max);
    out.root_pem = in.string(issuer_root_max);
    return out;
  });
}

Administrators administrators_of(const std::map<std::string, Bytes>& entries) {
  Administrators out;
  for (const auto& [key, value] : entries) {
    if (key == seed_judged_key || key == seed_finished_key) continue;
    if (key.starts_with(withdrawn_prefix) || entries.contains(withdrawn_key(key))) continue;
    try {
      if (key.starts_with(token_prefix)) {
        if (const auto digest = unhex(std::string_view(key).substr(token_prefix.size()), digest_bytes)) {
          out.tokens.push_back(decode_token(*digest, value));
          continue;
        }
      } else if (key.starts_with(issuer_prefix) && unhex(std::string_view(key).substr(issuer_prefix.size()), IssuerIdentity().size())) {
        out.issuers.push_back(decode_issuer(value));
        continue;
      }
    } catch (const BadAdministrator&) {
      // Named below, as a key that is not one of ours is.
    }
    out.refused.push_back(key);
  }
  return out;
}

std::vector<std::string> withdrawn_issuers(const std::map<std::string, Bytes>& entries) {
  std::vector<std::string> out;
  for (const auto& [key, value] : entries) {
    if (!key.starts_with(issuer_prefix) || !entries.contains(withdrawn_key(key))) continue;
    try {
      out.push_back(decode_issuer(value).url);
    } catch (const BadAdministrator&) {
      // It names no URL that can be told; its seeded identity still counts.
    }
  }
  return out;
}

}  // namespace aonbharr::node
