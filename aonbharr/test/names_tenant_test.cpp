//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The tenant record, format 3: TODO/2026-12-07-namespace-and-entries.md, "The tenant record,
// format 1" with the fields "A single-page app" adds and the headers by name of "Response headers by
// name", byte for byte; every value it does not define refused, formats 1 and 2 among them; one
// encoding for each record. A header's name is an RFC 9110 5.1 token, compared without case and so
// kept in lower case; those HTTP and Aonbharr answer for are refused.
// Host names are RFC 1035 2.3.1's labels, lower-case (RFC 9110 4.2.3 compares them without case),
// IDNA A-labels among them (RFC 5890 2.3.2.1); a wildcard is RFC 6125 6.4.3's whole left label.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aonbharr/names/path.h"
#include "aonbharr/names/tenant.h"
#include "dagda/heads/register_map.h"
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
  tenant.fallback = "/index.html";
  tenant.fallback_except = {"/.well-known/", "/assets/"};
  tenant.headers = {{"content-security-policy", "default-src 'self'"}, {"x-content-type-options", "nosniff"}};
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

TEST(NamesTenant, LaysOutFormatThreeAsTheDesignNoteSays) {
  const std::vector<std::pair<std::string, Bytes>> fields = {
      {"format", {0x03}},
      {"hosts: u16 count", {0x00, 0x02}},
      {"host", concat({{0x00, 0x00, 0x00, 0x0B}, text("example.org")})},
      {"host", concat({{0x00, 0x00, 0x00, 0x0F}, text("www.example.org")})},
      {"durability: durable", {0x02}},
      {"entries max: u64", {0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x42, 0x40}},
      {"upload max: u64", {0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00}},
      {"cache flags: max-age given", {0x10}},
      {"cache max-age: u32", {0x00, 0x00, 0x0E, 0x10}},
      {"index", concat({{0x00, 0x00, 0x00, 0x0A}, text("index.html")})},
      {"fallback", concat({{0x00, 0x00, 0x00, 0x0B}, text("/index.html")})},
      {"fallback except: u16 count", {0x00, 0x02}},
      {"prefix", concat({{0x00, 0x00, 0x00, 0x0D}, text("/.well-known/")})},
      {"prefix", concat({{0x00, 0x00, 0x00, 0x08}, text("/assets/")})},
      {"headers: u16 count", {0x00, 0x02}},
      {"header name", concat({{0x00, 0x00, 0x00, 0x17}, text("content-security-policy")})},
      {"header value", concat({{0x00, 0x00, 0x00, 0x12}, text("default-src 'self'")})},
      {"header name", concat({{0x00, 0x00, 0x00, 0x16}, text("x-content-type-options")})},
      {"header value", concat({{0x00, 0x00, 0x00, 0x07}, text("nosniff")})},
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
  most.fallback = "/" + std::string(path_max_bytes - 1, 'f');
  most.fallback_except = {"/", "/caf%C3%A9", "/" + std::string(path_max_bytes - 1, 'x')};
  most.headers.clear();
  for (const auto name : security_headers) most.headers.push_back({std::string(name), name == "x-content-type-options" ? "nosniff" : "a !~\"b"});
  most.headers.push_back({"!#$%&'*+-.^_`|~09az", "a"});
  most.headers.push_back({std::string(1024, 'x'), std::string(16384, 'v')});
  std::sort(most.headers.begin(), most.headers.end(), [](const TenantHeader& a, const TenantHeader& b) { return a.name < b.name; });
  most.entries_max = UINT64_MAX;
  most.upload_max = UINT64_MAX;
  most.upload_keys.push_back(UploadKey{"site-2", {}, "/"});
  most.upload_keys.push_back(UploadKey{"z", {}, "/caf%C3%A9/a:b"});
  EXPECT_EQ(decode_tenant(encode(most)), most);
}

// Every field written as raw values, so each can be set to what format 3 does not define.
struct RawKey {
  std::string id;
  std::string scope;
};

struct Raw {
  uint8_t format = 3;
  std::vector<std::string> hosts = {"example.org", "www.example.org"};
  uint8_t durability = 2;
  uint8_t flags = 0x10;
  uint32_t max_age = 3600;
  std::string index = "index.html";
  std::string fallback = "/index.html";
  std::vector<std::string> except = {"/.well-known/", "/assets/"};
  std::vector<std::pair<std::string, std::string>> headers = {{"content-security-policy", "default-src 'self'"}, {"x-content-type-options", "nosniff"}};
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
  out.string(raw.fallback);
  out.u16(static_cast<uint16_t>(raw.except.size()));
  for (const auto& prefix : raw.except) out.string(prefix);
  out.u16(static_cast<uint16_t>(raw.headers.size()));
  for (const auto& [name, value] : raw.headers) {
    out.string(name);
    out.string(value);
  }
  out.u16(static_cast<uint16_t>(raw.keys.size()));
  for (const auto& key : raw.keys) {
    out.string(key.id);
    out.raw(repeat(32, 0x66));
    out.string(key.scope);
  }
  out.raw(raw.trailing);
  return out.take();
}

TEST(NamesTenant, RefusesWhatFormatThreeDoesNotDefine) {
  ASSERT_EQ(decode_tenant(write(Raw{})), sample());
  const std::vector<std::pair<std::string, std::function<void(Raw&)>>> refused = {
      {"format 0", [](Raw& r) { r.format = 0; }},
      {"format 1", [](Raw& r) { r.format = 1; }},
      {"format 2", [](Raw& r) { r.format = 2; }},
      {"format 4", [](Raw& r) { r.format = 4; }},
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
      {"an index past the longest path", [](Raw& r) { r.index = std::string(path_max_bytes, 'i'); }},
      {"a fallback without its slash", [](Raw& r) { r.fallback = "index.html"; }},
      {"a fallback that is a directory", [](Raw& r) { r.fallback = "/app/"; }},
      {"a fallback at the root", [](Raw& r) { r.fallback = "/"; }},
      {"a fallback not in normal form", [](Raw& r) { r.fallback = "/a/../index.html"; }},
      {"a fallback with a query", [](Raw& r) { r.fallback = "/index.html?a"; }},
      {"a fallback past the longest path", [](Raw& r) { r.fallback = "/" + std::string(path_max_bytes, 'f'); }},
      {"exceptions without a fallback", [](Raw& r) { r.fallback = ""; }},
      {"exceptions out of order", [](Raw& r) { r.except = {"/b/", "/a/"}; }},
      {"an exception twice", [](Raw& r) { r.except = {"/a/", "/a/"}; }},
      {"an empty exception", [](Raw& r) { r.except = {""}; }},
      {"an exception not in normal form", [](Raw& r) { r.except = {"/a%7e"}; }},
      {"an exception past the longest path", [](Raw& r) { r.except = {"/" + std::string(path_max_bytes, 's')}; }},
      {"a header without a name", [](Raw& r) { r.headers = {{"", "a"}}; }},
      {"an upper-case header name", [](Raw& r) { r.headers = {{"Content-Security-Policy", "a"}}; }},
      {"a header name with a space", [](Raw& r) { r.headers = {{"x a", "a"}}; }},
      {"a header name with a colon", [](Raw& r) { r.headers = {{"x:a", "a"}}; }},
      {"a header name outside ASCII", [](Raw& r) { r.headers = {{"caf\xc3\xa9", "a"}}; }},
      {"a header name with a slash", [](Raw& r) { r.headers = {{"x/a", "a"}}; }},
      {"a header HTTP answers for", [](Raw& r) { r.headers = {{"set-cookie", "a=b"}}; }},
      {"headers out of order", [](Raw& r) { r.headers = {{"referrer-policy", "a"}, {"content-security-policy", "a"}}; }},
      {"a header twice", [](Raw& r) { r.headers = {{"x-a", "a"}, {"x-a", "a"}}; }},
      {"an empty header", [](Raw& r) { r.headers = {{"x-a", ""}}; }},
      {"a header with a space before it", [](Raw& r) { r.headers = {{"x-a", " a"}}; }},
      {"a header with a space after it", [](Raw& r) { r.headers = {{"x-a", "a "}}; }},
      {"a header with a line end", [](Raw& r) { r.headers = {{"x-a", "a\r\nSet-Cookie: b"}}; }},
      {"a header with a tab", [](Raw& r) { r.headers = {{"x-a", "a\tb"}}; }},
      {"a header with a DEL", [](Raw& r) { r.headers = {{"x-a", "a\x7f"}}; }},
      {"a header outside ASCII", [](Raw& r) { r.headers = {{"x-a", "caf\xc3\xa9"}}; }},
      {"a header with a NUL", [](Raw& r) { r.headers = {{"x-a", std::string("a\0b", 3)}}; }},
      {"a content type option but nosniff", [](Raw& r) { r.headers = {{"x-content-type-options", "sniff"}}; }},
      {"an upper-case key id", [](Raw& r) { r.keys = {{"Deploy", "/"}}; }},
      {"no key id", [](Raw& r) { r.keys = {{"", "/"}}; }},
      {"keys out of order", [](Raw& r) { r.keys = {{"b", "/"}, {"a", "/"}}; }},
      {"a key twice", [](Raw& r) { r.keys = {{"a", "/"}, {"a", "/x/"}}; }},
      {"no scope", [](Raw& r) { r.keys = {{"a", ""}}; }},
      {"a scope without its slash", [](Raw& r) { r.keys = {{"a", "site"}}; }},
      {"a scope not in normal form", [](Raw& r) { r.keys = {{"a", "/a/../b"}}; }},
      {"a scope with a lower-case escape", [](Raw& r) { r.keys = {{"a", "/caf%c3%a9"}}; }},
      {"a scope past the longest path", [](Raw& r) { r.keys = {{"a", "/" + std::string(path_max_bytes, 's')}}; }},
      {"a trailing byte", [](Raw& r) { r.trailing = {0x00}; }},
      {"past the bound", [](Raw& r) { r.trailing = repeat(tenant_max_bytes, 0x00); }},
  };
  for (const auto& [name, mutate] : refused) {
    Raw raw;
    mutate(raw);
    EXPECT_THROW(decode_tenant(write(raw)), BadTenant) << name;
  }
}

// The capability principle: nginx puts no bound on the headers a site adds, so nothing but the
// record's own bound, Dagda's register value, limits them.
TEST(NamesTenant, BoundsTheHeadersOnlyByTheRecord) {
  Raw raw;
  raw.headers = {{"content-security-policy", std::string(32768, 'a')}, {"referrer-policy", std::string(16384, 'a')}};
  const Tenant full = decode_tenant(write(raw));
  EXPECT_EQ(encode(full), write(raw));
  EXPECT_EQ(tenant_max_bytes, dagda::heads::RegisterMap::value_max_bytes);

  raw.headers[1].second = std::string(tenant_max_bytes - 32768, 'a');
  EXPECT_THROW(decode_tenant(write(raw)), BadTenant);
  Tenant past = full;
  past.headers[1].value = raw.headers[1].second;
  EXPECT_THROW(encode(past), BadTenant);
}

// The ten a single-page app needs, each with its own setting, and each a name a tenant may set.
TEST(NamesTenant, NamesEachHeader) {
  const std::vector<std::string_view> names = {"content-security-policy",      "content-security-policy-report-only",
                                               "x-content-type-options",       "referrer-policy",
                                               "permissions-policy",           "x-frame-options",
                                               "strict-transport-security",    "cross-origin-opener-policy",
                                               "cross-origin-embedder-policy", "cross-origin-resource-policy"};
  ASSERT_EQ(names.size(), security_headers.size());
  for (std::size_t i = 0; i < names.size(); ++i) {
    EXPECT_EQ(security_headers[i], names[i]);
    EXPECT_TRUE(is_tenant_header_name(names[i])) << names[i];
  }
}

// "Refused, because HTTP, Aonbharr or Dannan answer for them": framing (RFC 9112 6, RFC 9110 7.6.1),
// representation metadata (RFC 9110 8), validators and caching (RFC 9110 8.8, RFC 9111 5),
// redirection and authentication (RFC 9110 10.2.2, 11), cookies (RFC 6265), digests (RFC 9530),
// Alt-Svc (RFC 7838), CORS (Fetch, Dannan's); anything else is the tenant's.
TEST(NamesTenant, RefusesTheHeadersHttpAnswersFor) {
  const std::vector<std::string_view> refused = {"accept-ranges",
                                                 "age",
                                                 "allow",
                                                 "alt-svc",
                                                 "alt-used",
                                                 "authorization",
                                                 "cache-control",
                                                 "connection",
                                                 "content-disposition",
                                                 "content-encoding",
                                                 "content-language",
                                                 "content-length",
                                                 "content-location",
                                                 "content-md5",
                                                 "content-range",
                                                 "content-type",
                                                 "content-digest",
                                                 "cookie",
                                                 "date",
                                                 "digest",
                                                 "etag",
                                                 "expect",
                                                 "expires",
                                                 "host",
                                                 "http2-settings",
                                                 "keep-alive",
                                                 "last-modified",
                                                 "location",
                                                 "pragma",
                                                 "range",
                                                 "repr-digest",
                                                 "retry-after",
                                                 "server",
                                                 "set-cookie",
                                                 "set-cookie2",
                                                 "te",
                                                 "trailer",
                                                 "transfer-encoding",
                                                 "upgrade",
                                                 "vary",
                                                 "want-content-digest",
                                                 "want-digest",
                                                 "want-repr-digest",
                                                 "www-authenticate",
                                                 "proxy-authenticate",
                                                 "proxy-authorization",
                                                 "proxy-connection",
                                                 "proxy-x",
                                                 "access-control-allow-origin",
                                                 "access-control-allow-credentials",
                                                 "access-control-x",
                                                 "sec-websocket-accept",
                                                 "sec-x"};
  for (const auto name : refused) {
    EXPECT_FALSE(is_tenant_header_name(name)) << name;
    Tenant tenant = sample();
    tenant.headers = {{std::string(name), "a"}};
    EXPECT_THROW(encode(tenant), BadTenant) << name;
  }
  const std::vector<std::string_view> allowed = {"x-robots-tag",
                                                 "link",
                                                 "report-to",
                                                 "reporting-endpoints",
                                                 "nel",
                                                 "origin-agent-cluster",
                                                 "x-dns-prefetch-control",
                                                 "x-permitted-cross-domain-policies",
                                                 "content-security-policy",
                                                 "proxy",
                                                 "sec",
                                                 "access-control",
                                                 "x-access-control-allow-origin",
                                                 "x-set-cookie"};
  for (const auto name : allowed) {
    EXPECT_TRUE(is_tenant_header_name(name)) << name;
    Tenant tenant = sample();
    tenant.headers = {{std::string(name), "a"}};
    EXPECT_EQ(decode_tenant(encode(tenant)), tenant) << name;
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
      {"a fallback that is a directory", [](Tenant& t) { t.fallback = "/app/"; }},
      {"exceptions without a fallback", [](Tenant& t) { t.fallback.clear(); }},
      {"exceptions out of order", [](Tenant& t) { t.fallback_except = {"/b/", "/a/"}; }},
      {"a header HTTP answers for", [](Tenant& t) { t.headers = {{"content-length", "1"}}; }},
      {"an upper-case header name", [](Tenant& t) { t.headers = {{"X-Robots-Tag", "a"}}; }},
      {"headers out of order", [](Tenant& t) { t.headers = {{"referrer-policy", "a"}, {"content-security-policy", "a"}}; }},
      {"a header with a line end", [](Tenant& t) { t.headers = {{"referrer-policy", "a\n"}}; }},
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

// The same note, "Two records for one tenant": what is served while both stand.
UploadKey key_of(const std::string& id, uint8_t verifier, const std::string& scope = "/") {
  UploadKey key;
  key.id = id;
  key.verifier.fill(verifier);
  key.scope = scope;
  return key;
}

TEST(NamesTenant, OneRecordStandsAsItIs) { EXPECT_EQ(standing_tenant({sample()}), sample()); }

TEST(NamesTenant, OfTwoRecordsTheGreatestsSettingsStand) {
  auto later = sample();
  later.headers = {{"x-frame-options", "DENY"}};
  later.hosts = {"example.net"};
  EXPECT_EQ(standing_tenant({later, sample()}), later);
}

TEST(NamesTenant, ARetiredRecordBeatsAnyOtherInEitherOrder) {
  auto retired = sample();
  retired.hosts.clear();
  retired.upload_keys.clear();
  EXPECT_TRUE(is_retired(retired));
  EXPECT_FALSE(is_retired(sample()));
  EXPECT_EQ(standing_tenant({sample(), retired}), retired);
  EXPECT_EQ(standing_tenant({retired, sample()}), retired);
}

TEST(NamesTenant, AKeyWithdrawnOnEitherSideStaysWithdrawn) {
  auto one = sample();
  auto other = sample();
  one.upload_keys = {key_of("build", 1), key_of("deploy", 2)};
  other.upload_keys = {key_of("deploy", 2)};
  EXPECT_EQ(standing_tenant({one, other}).upload_keys, other.upload_keys);
  EXPECT_EQ(standing_tenant({other, one}).upload_keys, other.upload_keys);
}

TEST(NamesTenant, AKeyTheRecordsHoldDifferentlyDoesNotStand) {
  auto one = sample();
  auto other = sample();
  one.upload_keys = {key_of("a", 1), key_of("b", 2, "/wide/"), key_of("c", 3)};
  other.upload_keys = {key_of("a", 9), key_of("b", 2, "/wide/narrow/"), key_of("c", 3)};
  EXPECT_EQ(standing_tenant({one, other}).upload_keys, std::vector<UploadKey>{key_of("c", 3)});
}

// The keys gone from every record do not make it a retired one: its hosts are served.
TEST(NamesTenant, RecordsWithNoKeyInCommonStillServe) {
  auto one = sample();
  auto other = sample();
  one.upload_keys = {key_of("a", 1)};
  other.upload_keys = {key_of("b", 2)};
  const auto stands = standing_tenant({one, other});
  EXPECT_TRUE(stands.upload_keys.empty());
  EXPECT_EQ(stands.hosts, one.hosts);
}

}  // namespace
}  // namespace aonbharr::names
