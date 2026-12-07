//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The tenant record, format 1: TODO/2026-12-07-namespace-and-entries.md, "The tenant record,
// format 1", byte for byte; every value it does not define refused; one encoding for each record.
// Host names are RFC 1035 2.3.1's labels, lower-case (RFC 9110 4.2.3 compares them without case),
// IDNA A-labels among them (RFC 5890 2.3.2.1); a wildcard is RFC 6125 6.4.3's whole left label.

#include <gtest/gtest.h>

#include <cstdint>
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant.h"
#include "dannan/net/codec.h"

namespace aonbharr::names {
namespace {

using dannan::net::Bytes;

Bytes repeat(std::size_t count, uint8_t value) { return Bytes(count, value); }

Bytes text(std::string_view value) { return Bytes(value.begin(), value.end()); }

Bytes concat(std::initializer_list<Bytes> parts) {
  Bytes out;
  for (const auto& part : parts) out.insert(out.end(), part.begin(), part.end());
  return out;
}

Tenant sample() {
  Tenant tenant;
  tenant.hosts = {"example.org", "www.example.org"};
  tenant.durability = Durability::durable;
  tenant.entries_max = 1000000;
  tenant.upload_max = 1ull << 26;
  tenant.cache.max_age = 3600;
  tenant.index = "index.html";
  UploadKey key;
  key.id = "deploy";
  key.verifier.fill(0x66);
  key.scope = "/site/";
  tenant.upload_keys = {key};
  return tenant;
}

TEST(NamesTenant, KnowsATenantId) {
  const std::vector<std::string> accepted = {"a", "0", "acme", "acme-2", "a-b-c", std::string(label_max_bytes, 'a')};
  for (const auto& id : accepted) EXPECT_TRUE(is_tenant_id(id)) << id;
  const std::vector<std::string> refused = {"", "-a", "a-", "-", "A", "Acme", "a_b", "a.b", "a b", "caf\xc3\xa9", std::string(label_max_bytes + 1, 'a')};
  for (const auto& id : refused) EXPECT_FALSE(is_tenant_id(id)) << id;
}

TEST(NamesTenant, KnowsAHostName) {
  const std::string longest = std::string(63, 'a') + "." + std::string(63, 'b') + "." + std::string(63, 'c') + "." + std::string(61, 'd');
  ASSERT_EQ(longest.size(), host_max_bytes);
  const std::vector<std::string> accepted = {"example.org", "a", "localhost", "xn--caf-dma.example", "*.example.org", "a-b.c0", std::string(63, 'a') + ".org",
                                             longest};
  for (const auto& host : accepted) EXPECT_TRUE(is_host(host)) << host;
  const std::vector<std::string> refused = {"",
                                            "*",
                                            "*.",
                                            "Example.org",
                                            "a..b",
                                            ".a",
                                            "a.",
                                            "-a.org",
                                            "a-.org",
                                            "a.*.org",
                                            "*a.org",
                                            "**.org",
                                            "a_b.org",
                                            "a b.org",
                                            "caf\xc3\xa9.org",
                                            std::string(64, 'a') + ".org",
                                            longest + "e"};
  for (const auto& host : refused) EXPECT_FALSE(is_host(host)) << host;
}

TEST(NamesTenant, LaysOutFormatOneAsTheDesignNoteSays) {
  const std::vector<std::pair<std::string, Bytes>> fields = {
      {"format", {0x01}},
      {"hosts: u16 count", {0x00, 0x02}},
      {"host", concat({{0x00, 0x00, 0x00, 0x0B}, text("example.org")})},
      {"host", concat({{0x00, 0x00, 0x00, 0x0F}, text("www.example.org")})},
      {"durability: durable", {0x02}},
      {"entries max: u64", {0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x42, 0x40}},
      {"upload max: u64", {0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00}},
      {"cache flags: max-age given", {0x10}},
      {"cache max-age: u32", {0x00, 0x00, 0x0E, 0x10}},
      {"index", concat({{0x00, 0x00, 0x00, 0x0A}, text("index.html")})},
      {"upload keys: u16 count", {0x00, 0x01}},
      {"key id", concat({{0x00, 0x00, 0x00, 0x06}, text("deploy")})},
      {"key verifier: raw 32", repeat(32, 0x66)},
      {"key scope", concat({{0x00, 0x00, 0x00, 0x06}, text("/site/")})},
  };
  Bytes expected;
  for (const auto& [name, bytes] : fields) expected.insert(expected.end(), bytes.begin(), bytes.end());
  EXPECT_EQ(encode(sample()), expected);
  EXPECT_EQ(decode_tenant(expected), sample());
}

TEST(NamesTenant, RoundTripsEverythingItCarries) {
  Tenant least;
  least.durability = Durability::replicated;
  least.index = "";
  EXPECT_EQ(decode_tenant(encode(least)), least);

  Tenant most = sample();
  most.hosts = {"*.example.org", "a.example.org", "example.org", "xn--caf-dma.example"};
  most.cache = {.no_store = true, .no_cache = true, .immutable = true, .max_age = 0};
  most.index = "default%20page.htm";
  most.entries_max = UINT64_MAX;
  most.upload_max = UINT64_MAX;
  most.upload_keys.push_back(UploadKey{"site-2", {}, "/"});
  most.upload_keys.push_back(UploadKey{"z", {}, "/caf%C3%A9/a:b"});
  EXPECT_EQ(decode_tenant(encode(most)), most);
}

// Every field written as raw values, so each can be set to what format 1 does not define.
struct RawKey {
  std::string id;
  std::string scope;
};

struct Raw {
  uint8_t format = 1;
  std::vector<std::string> hosts = {"example.org", "www.example.org"};
  uint8_t durability = 2;
  uint8_t flags = 0x10;
  uint32_t max_age = 3600;
  std::string index = "index.html";
  std::vector<RawKey> keys = {{"deploy", "/site/"}};
  Bytes trailing;
};

Bytes write(const Raw& raw) {
  dannan::net::Writer out;
  out.u8(raw.format);
  out.u16(static_cast<uint16_t>(raw.hosts.size()));
  for (const auto& host : raw.hosts) out.string(host);
  out.u8(raw.durability);
  out.u64(1000000);
  out.u64(1ull << 26);
  out.u8(raw.flags);
  out.u32(raw.max_age);
  out.string(raw.index);
  out.u16(static_cast<uint16_t>(raw.keys.size()));
  for (const auto& key : raw.keys) {
    out.string(key.id);
    out.raw(repeat(32, 0x66));
    out.string(key.scope);
  }
  out.raw(raw.trailing);
  return out.take();
}

TEST(NamesTenant, RefusesWhatFormatOneDoesNotDefine) {
  ASSERT_EQ(decode_tenant(write(Raw{})), sample());
  const std::vector<std::pair<std::string, std::function<void(Raw&)>>> refused = {
      {"format 0", [](Raw& r) { r.format = 0; }},
      {"format 2", [](Raw& r) { r.format = 2; }},
      {"hosts out of order", [](Raw& r) { r.hosts = {"www.example.org", "example.org"}; }},
      {"a host twice", [](Raw& r) { r.hosts = {"example.org", "example.org"}; }},
      {"an upper-case host", [](Raw& r) { r.hosts = {"Example.org"}; }},
      {"a bare wildcard", [](Raw& r) { r.hosts = {"*"}; }},
      {"a 254-byte host", [](Raw& r) { r.hosts = {std::string(254, 'a')}; }},
      {"durability 0", [](Raw& r) { r.durability = 0; }},
      {"durability 3", [](Raw& r) { r.durability = 3; }},
      {"a cache default that inherits", [](Raw& r) { r.flags = 0x01, r.max_age = 0; }},
      {"an unknown cache flag", [](Raw& r) { r.flags = 0x30; }},
      {"a max-age without its flag", [](Raw& r) { r.flags = 0x00; }},
      {"index '.'", [](Raw& r) { r.index = "."; }},
      {"index '..'", [](Raw& r) { r.index = ".."; }},
      {"an index of two segments", [](Raw& r) { r.index = "a/b"; }},
      {"an index not in normal form", [](Raw& r) { r.index = "a%7e"; }},
      {"an index with a space", [](Raw& r) { r.index = "a b"; }},
      {"a 256-byte index", [](Raw& r) { r.index = std::string(256, 'i'); }},
      {"an upper-case key id", [](Raw& r) { r.keys = {{"Deploy", "/"}}; }},
      {"no key id", [](Raw& r) { r.keys = {{"", "/"}}; }},
      {"keys out of order", [](Raw& r) { r.keys = {{"b", "/"}, {"a", "/"}}; }},
      {"a key twice", [](Raw& r) { r.keys = {{"a", "/"}, {"a", "/x/"}}; }},
      {"no scope", [](Raw& r) { r.keys = {{"a", ""}}; }},
      {"a scope without its slash", [](Raw& r) { r.keys = {{"a", "site"}}; }},
      {"a scope not in normal form", [](Raw& r) { r.keys = {{"a", "/a/../b"}}; }},
      {"a scope with a lower-case escape", [](Raw& r) { r.keys = {{"a", "/caf%c3%a9"}}; }},
      {"a 1025-byte scope", [](Raw& r) { r.keys = {{"a", "/" + std::string(scope_max_bytes, 's')}}; }},
      {"a trailing byte", [](Raw& r) { r.trailing = {0x00}; }},
      {"past the bound", [](Raw& r) { r.trailing = repeat(tenant_max_bytes, 0x00); }},
  };
  for (const auto& [name, mutate] : refused) {
    Raw raw;
    mutate(raw);
    EXPECT_THROW(decode_tenant(write(raw)), BadTenant) << name;
  }
}

TEST(NamesTenant, RefusesEveryTruncation) {
  const Bytes whole = write(Raw{});
  for (std::size_t size = 0; size < whole.size(); ++size) EXPECT_THROW(decode_tenant(std::span(whole.data(), size)), BadTenant) << size;
}

TEST(NamesTenant, WritesNothingItCouldNotRead) {
  const std::vector<std::pair<std::string, std::function<void(Tenant&)>>> refused = {
      {"hosts out of order", [](Tenant& t) { t.hosts = {"b.org", "a.org"}; }},
      {"a host twice", [](Tenant& t) { t.hosts = {"a.org", "a.org"}; }},
      {"a bad host", [](Tenant& t) { t.hosts = {"a..org"}; }},
      {"durability 3", [](Tenant& t) { t.durability = static_cast<Durability>(3); }},
      {"a cache default that inherits", [](Tenant& t) { t.cache = {.inherit = true}; }},
      {"a cache policy that inherits and sets", [](Tenant& t) { t.cache = {.inherit = true, .no_store = true}; }},
      {"an index of two segments", [](Tenant& t) { t.index = "a/b"; }},
      {"keys out of order", [](Tenant& t) { t.upload_keys = {UploadKey{"b", {}, "/"}, UploadKey{"a", {}, "/"}}; }},
      {"a bad key id", [](Tenant& t) { t.upload_keys = {UploadKey{"a_b", {}, "/"}}; }},
      {"a scope not in normal form", [](Tenant& t) { t.upload_keys = {UploadKey{"a", {}, "/a/./b"}}; }},
  };
  for (const auto& [name, mutate] : refused) {
    Tenant tenant = sample();
    mutate(tenant);
    EXPECT_THROW(encode(tenant), BadTenant) << name;
  }
}

}  // namespace
}  // namespace aonbharr::names
