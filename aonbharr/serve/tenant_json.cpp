//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/tenant_json.h"

#include <algorithm>
#include <cstdint>
#include <set>
#include <span>
#include <utility>

#include "aonbharr/serve/cache_control.h"
#include "dannan/identity/crypto.h"

namespace aonbharr::serve {

namespace json = dannan::json;
using dannan::admin::Call;
using dannan::admin::Code;
using dannan::http::Headers;
using Field = boost::beast::http::field;

namespace {

const json::value& member(const json::object& body, std::string_view name) {
  const auto found = body.find(name);
  if (found == body.end()) throw BadBody(std::string(name) + " is required");
  return found->value();
}

uint64_t count_of(const json::object& body, std::string_view name) {
  const auto& value = member(body, name);
  if (value.is_uint64()) return value.as_uint64();
  if (value.is_int64() && value.as_int64() >= 0) return static_cast<uint64_t>(value.as_int64());
  throw BadBody(std::string(name) + " is a whole number from 0");
}

// Ascending, as a record holds it; a repeat is refused, not merged, as the caller meant two.
std::vector<std::string> texts_of(const json::object& body, std::string_view name) {
  const auto& value = member(body, name);
  if (!value.is_array()) throw BadBody(std::string(name) + " is an array of strings");
  std::set<std::string> out;
  for (const auto& item : value.as_array()) {
    if (!item.is_string()) throw BadBody(std::string(name) + " is an array of strings");
    if (!out.emplace(item.as_string()).second) throw BadBody(std::string(name) + " repeats an item");
  }
  return {out.begin(), out.end()};
}

}  // namespace

void refuse_for_now(Call& call, const Code& code, const std::string& message) {
  Headers headers;
  headers.set(Field::retry_after, "1");
  call.refuse(code, message, std::move(headers));
}

Headers tagged(std::string tag) {
  Headers headers;
  headers.set(Field::etag, std::move(tag));
  return headers;
}

json::object tenant_json(const std::string& id, const names::Tenant& tenant) {
  json::array hosts, fallback_except, upload_keys;
  for (const auto& host : tenant.hosts) hosts.emplace_back(host);
  for (const auto& prefix : tenant.fallback_except) fallback_except.emplace_back(prefix);
  for (const auto& key : tenant.upload_keys) upload_keys.emplace_back(json::object{{"id", key.id}, {"scope", key.scope}});
  json::object headers;
  for (const auto& header : tenant.headers) headers[header.name] = header.value;
  return {
      {"id", id},
      {"hosts", std::move(hosts)},
      {"durability", std::string(names::durability_name(tenant.durability))},
      {"entries_max", tenant.entries_max},
      {"upload_max", tenant.upload_max},
      {"cache", cache_control(tenant.cache)},
      {"index", tenant.index},
      {"fallback", tenant.fallback},
      {"fallback_except", std::move(fallback_except)},
      {"headers", std::move(headers)},
      {"upload_keys", std::move(upload_keys)},
  };
}

std::string tenant_tag(const names::Tenant& tenant) {
  dannan::identity::Sha256Hasher hasher;
  const auto bytes = names::encode(tenant);
  hasher.update(std::span<const uint8_t>(bytes));
  return "\"" + dannan::identity::hex(hasher.finish()) + "\"";
}

std::vector<Call::Field> tenant_body_fields(std::string_view called) {
  std::vector<Call::Field> out;
  if (!called.empty()) out.push_back({std::string(called), json::kind::null, true});
  for (const auto name : {"hosts", "durability", "entries_max", "upload_max", "cache", "index", "fallback", "fallback_except", "headers"})
    out.push_back({name, json::kind::null, true});
  return out;
}

std::string text_of(const json::object& body, std::string_view name) {
  const auto& value = member(body, name);
  if (!value.is_string()) throw BadBody(std::string(name) + " is a string");
  return std::string(value.as_string());
}

names::Tenant tenant_of(const json::object& body, std::size_t cache_bytes) {
  names::Tenant out;
  out.hosts = texts_of(body, "hosts");
  const auto durability = names::durability_named(text_of(body, "durability"));
  if (!durability) throw BadBody("durability is persisted, replicated or durable");
  out.durability = *durability;
  out.entries_max = count_of(body, "entries_max");
  out.upload_max = count_of(body, "upload_max");
  const auto cache = text_of(body, "cache");
  const auto asked = read_cache_control({cache}, cache_bytes);
  if (!asked.refused.empty()) throw BadBody("cache: " + asked.refused);
  out.cache = asked.policy.value_or(names::CachePolicy{});
  out.index = text_of(body, "index");
  out.fallback = text_of(body, "fallback");
  out.fallback_except = texts_of(body, "fallback_except");
  const auto& headers = member(body, "headers");
  if (!headers.is_object()) throw BadBody("headers is an object of strings");
  for (const auto& header : headers.as_object()) {
    if (!header.value().is_string()) throw BadBody("headers is an object of strings");
    out.headers.push_back({std::string(header.key()), std::string(header.value().as_string())});
  }
  std::sort(out.headers.begin(), out.headers.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
  return out;
}

std::optional<std::vector<std::string>> if_match_tags(const std::vector<std::string_view>& lines) {
  std::vector<std::string> out;
  for (auto rest : lines) {
    while (!rest.empty()) {
      const auto start = rest.find_first_not_of(" \t,");
      if (start == std::string_view::npos) break;
      rest.remove_prefix(start);
      if (rest.front() == '*') {
        if (lines.size() != 1 || rest.find_first_not_of(" \t", 1) != std::string_view::npos || !out.empty())
          throw BadBody("If-Match is * alone, or a list of tags");
        return std::nullopt;
      }
      const std::size_t open = rest.starts_with("W/") ? 2 : 0;
      if (rest.size() <= open || rest[open] != '"') throw BadBody("If-Match is a list of tags (RFC 9110 8.8.3)");
      const auto close = rest.find('"', open + 1);
      if (close == std::string_view::npos) throw BadBody("If-Match is a list of tags (RFC 9110 8.8.3)");
      out.emplace_back(rest.substr(0, close + 1));
      rest.remove_prefix(close + 1);
      const auto next = rest.find_first_not_of(" \t");
      if (next != std::string_view::npos && rest[next] != ',') throw BadBody("If-Match is a list of tags (RFC 9110 8.8.3)");
    }
  }
  return out;
}

}  // namespace aonbharr::serve
