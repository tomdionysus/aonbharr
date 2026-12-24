//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The change `aonbharrd set-tenant` leaves, format 4: TODO/2026-12-07-namespace-and-entries.md, "A
// single-page app", "Changing a tenant", with the headers field of "Response headers by name", and
// the fields of hosts, durability, bounds and index of TODO/2026-12-14-admin-api.md ("The change,
// format 3"), and the base of "Two records for one tenant", the digest of the entry the change was begun
// on, byte for byte; every value it does not define refused, formats 1 to 3 among them;
// one encoding for each change. Only what is named changes, an empty value clears it, and clearing
// the fallback clears its exceptions. Settings given whole (the admin API's PUT) are a change that
// names every setting and leaves the keys alone.

#include <gtest/gtest.h>

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aonbharr/names/path.h"
#include "aonbharr/names/tenant_change.h"
#include "dagda/heads/register_map.h"
#include "dannan/net/codec.h"

namespace aonbharr::names {
namespace {

using dannan::net::Bytes;

TenantChange sample() {
  TenantChange change;
  change.left = 0x693A0E80;
  change.fallback = "/index.html";
  change.fallback_except = {"/assets/"};
  change.cache = CachePolicy{.no_cache = true, .max_age = 60};
  change.headers = {{"content-security-policy", "a b"}, {"referrer-policy", ""}};
  change.base.emplace().bytes.front() = 0x01;
  change.base->bytes.back() = 0x09;
  return change;
}

Tenant standing() {
  Tenant tenant;
  tenant.hosts = {"acme.org"};
  tenant.entries_max = 1000;
  tenant.upload_max = 1 << 20;
  tenant.cache.max_age = 3600;
  tenant.fallback = "/app.html";
  tenant.fallback_except = {"/static/"};
  tenant.headers = {{"referrer-policy", "no-referrer"}, {"x-frame-options", "DENY"}};
  tenant.upload_keys = {UploadKey{"first", {}, "/"}};
  return tenant;
}

// Every field, the base included.
TenantChange every_field() {
  TenantChange change = sample();
  change.hosts = {"a.org", "b.org"};
  change.durability = Durability::replicated;
  change.entries_max = 1000;
  change.upload_max = 1 << 20;
  change.index = "";
  return change;
}

TEST(NamesTenantChange, LaysOutFormatFourAsTheDesignNotesSay) {
  const std::vector<std::pair<std::string, Bytes>> fields = {
      {"format", {0x04}},
      {"left: i64 seconds", {0x00, 0x00, 0x00, 0x00, 0x69, 0x3A, 0x0E, 0x80}},
      {"fields: u8 count", {0x0A}},
      {"1, fallback", {0x01, 0x00, 0x00, 0x00, 0x0B, '/', 'i', 'n', 'd', 'e', 'x', '.', 'h', 't', 'm', 'l'}},
      {"2, its exceptions: u16 count, strings", {0x02, 0x00, 0x01, 0x00, 0x00, 0x00, 0x08, '/', 'a', 's', 's', 'e', 't', 's', '/'}},
      {"3, cache: flags, u32 max-age", {0x03, 0x14, 0x00, 0x00, 0x00, 0x3C}},
      {"4, base: the entry's digest, 32 bytes", {0x04, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                                 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09}},
      {"5, hosts: u16 count, strings", {0x05, 0x00, 0x02, 0x00, 0x00, 0x00, 0x05, 'a', '.', 'o', 'r', 'g', 0x00, 0x00, 0x00, 0x05, 'b', '.', 'o', 'r', 'g'}},
      {"6, durability: u8, replicated", {0x06, 0x01}},
      {"7, entries_max: u64", {0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0xE8}},
      {"8, upload_max: u64", {0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00}},
      {"9, index: string, none", {0x09, 0x00, 0x00, 0x00, 0x00}},
      {"16, headers: u16 count", {0x10, 0x00, 0x02}},
      {"a header: name, value", {0x00, 0x00, 0x00, 0x17, 'c', 'o', 'n', 't', 'e', 'n', 't',  '-',  's',  'e',  'c', 'u', 'r',
                                 'i',  't',  'y',  '-',  'p', 'o', 'l', 'i', 'c', 'y', 0x00, 0x00, 0x00, 0x03, 'a', ' ', 'b'}},
      {"a header taken away: name, no value",
       {0x00, 0x00, 0x00, 0x0F, 'r', 'e', 'f', 'e', 'r', 'r', 'e', 'r', '-', 'p', 'o', 'l', 'i', 'c', 'y', 0x00, 0x00, 0x00, 0x00}},
  };
  const Bytes written = encode(every_field());
  std::size_t at = 0;
  for (const auto& [name, bytes] : fields) {
    ASSERT_LE(at + bytes.size(), written.size()) << name;
    EXPECT_EQ(Bytes(written.begin() + static_cast<std::ptrdiff_t>(at), written.begin() + static_cast<std::ptrdiff_t>(at + bytes.size())), bytes) << name;
    at += bytes.size();
  }
  EXPECT_EQ(at, written.size());
  EXPECT_EQ(decode_tenant_change(written), every_field());
}

TEST(NamesTenantChange, RoundTripsEachFieldAlone) {
  const std::vector<std::function<void(TenantChange&)>> alone = {
      [](TenantChange& c) { c.fallback = ""; },
      [](TenantChange& c) { c.fallback = "/" + std::string(path_max_bytes - 1, 'f'); },
      [](TenantChange& c) { c.fallback_except.emplace(); },
      [](TenantChange& c) { c.fallback_except = {"/a/", "/b"}; },
      [](TenantChange& c) { c.cache = CachePolicy{}; },
      [](TenantChange& c) { c.cache = CachePolicy{.no_store = true}; },
      [](TenantChange& c) { c.headers = {{"cross-origin-resource-policy", "same-origin"}}; },
      [](TenantChange& c) { c.headers = {{"content-security-policy", std::string(32768, 'a')}}; },
      [](TenantChange& c) { c.headers = {{"content-security-policy", ""}}; },
      [](TenantChange& c) { c.headers = {{"x-robots-tag", "noindex"}, {std::string(1024, 'x'), ""}}; },
      [](TenantChange& c) { c.hosts.emplace(); },
      [](TenantChange& c) { c.hosts = {"*.acme.org", "acme.org"}; },
      [](TenantChange& c) { c.durability = Durability::durable; },
      [](TenantChange& c) { c.entries_max = 0; },
      [](TenantChange& c) { c.upload_max = UINT64_MAX; },
      [](TenantChange& c) { c.index = "home.htm"; },
  };
  for (std::size_t i = 0; i < alone.size(); ++i) {
    TenantChange change;
    alone[i](change);
    EXPECT_EQ(decode_tenant_change(encode(change)), change) << i;
  }
}

struct RawChange {
  uint8_t format = 4;
  int64_t left = 5;
  uint8_t count = 1;
  std::function<void(dannan::net::Writer&)> fields = [](dannan::net::Writer& out) {
    out.u8(1);
    out.string("/index.html");
  };
};

Bytes write(const RawChange& raw) {
  dannan::net::Writer out;
  out.u8(raw.format);
  out.i64(raw.left);
  out.u8(raw.count);
  raw.fields(out);
  return out.take();
}

TEST(NamesTenantChange, RefusesWhatFormatFourDoesNotDefine) {
  ASSERT_NO_THROW((void)decode_tenant_change(write(RawChange{})));
  const auto header = [](dannan::net::Writer& out, uint8_t field, const std::string& value) {
    out.u8(field);
    out.string(value);
  };
  // Field 16 with these headers, each a name and a value.
  const auto headers = [](dannan::net::Writer& out, const std::vector<std::pair<std::string, std::string>>& each) {
    out.u8(16);
    out.u16(static_cast<uint16_t>(each.size()));
    for (const auto& [name, value] : each) {
      out.string(name);
      out.string(value);
    }
  };
  using dannan::net::Writer;
  const std::vector<std::pair<std::string, std::function<void(RawChange&)>>> refused = {
      {"format 0", [](RawChange& r) { r.format = 0; }},
      {"format 1", [](RawChange& r) { r.format = 1; }},
      {"format 2", [](RawChange& r) { r.format = 2; }},
      {"format 3", [](RawChange& r) { r.format = 3; }},
      {"format 5", [](RawChange& r) { r.format = 5; }},
      {"left before the epoch", [](RawChange& r) { r.left = -1; }},
      {"a change of nothing",
       [](RawChange& r) {
         r.count = 0;
         r.fields = [](Writer&) {};
       }},
      {"a count past the fields", [](RawChange& r) { r.count = 2; }},
      {"bytes after the fields",
       [](RawChange& r) {
         r.fields = [](Writer& out) {
           out.u8(1);
           out.string("/index.html");
           out.u8(0);
         };
       }},
      {"field 0", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 0, "a"); }; }},
      {"a base and nothing else",
       [](RawChange& r) {
         r.fields = [](Writer& out) {
           out.u8(4);
           out.fixed(dannan::identity::Hash256{}.bytes);
         };
       }},
      {"field 10", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 10, "a"); }; }},
      {"hosts out of order",
       [](RawChange& r) {
         r.fields = [](Writer& out) {
           out.u8(5);
           out.u16(2);
           out.string("b.org");
           out.string("a.org");
         };
       }},
      {"a host twice",
       [](RawChange& r) {
         r.fields = [](Writer& out) {
           out.u8(5);
           out.u16(2);
           out.string("a.org");
           out.string("a.org");
         };
       }},
      {"a host outside the grammar",
       [](RawChange& r) {
         r.fields = [](Writer& out) {
           out.u8(5);
           out.u16(1);
           out.string("A.org");
         };
       }},
      {"more hosts than bytes",
       [](RawChange& r) {
         r.fields = [](Writer& out) {
           out.u8(5);
           out.u16(UINT16_MAX);
         };
       }},
      {"durability 0",
       [](RawChange& r) {
         r.fields = [](Writer& out) {
           out.u8(6);
           out.u8(0);
         };
       }},
      {"durability 3",
       [](RawChange& r) {
         r.fields = [](Writer& out) {
           out.u8(6);
           out.u8(3);
         };
       }},
      {"an entries bound cut short",
       [](RawChange& r) {
         r.fields = [](Writer& out) {
           out.u8(7);
           out.u32(1);
         };
       }},
      {"an index of two segments", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 9, "a/b.html"); }; }},
      {"an index of ..", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 9, ".."); }; }},
      {"field 17, format 1's first header", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 17, "a"); }; }},
      {"field 17 taken away", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 17, ""); }; }},
      {"no headers", [&](RawChange& r) { r.fields = [=](Writer& out) { headers(out, {}); }; }},
      {"more headers than bytes",
       [](RawChange& r) {
         r.fields = [](Writer& out) {
           out.u8(16);
           out.u16(UINT16_MAX);
         };
       }},
      {"a field twice",
       [&](RawChange& r) {
         r.count = 2;
         r.fields = [=](Writer& out) {
           headers(out, {{"x-a", "a"}});
           headers(out, {{"x-b", "a"}});
         };
       }},
      {"fields out of order",
       [&](RawChange& r) {
         r.count = 2;
         r.fields = [=](Writer& out) {
           headers(out, {{"x-a", "a"}});
           header(out, 1, "/index.html");
         };
       }},
      {"a fallback that is a directory", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 1, "/app/"); }; }},
      {"headers out of order", [&](RawChange& r) { r.fields = [=](Writer& out) { headers(out, {{"x-b", "a"}, {"x-a", "a"}}); }; }},
      {"a header twice", [&](RawChange& r) { r.fields = [=](Writer& out) { headers(out, {{"x-a", "a"}, {"x-a", ""}}); }; }},
      {"a header without a name", [&](RawChange& r) { r.fields = [=](Writer& out) { headers(out, {{"", "a"}}); }; }},
      {"an upper-case header name", [&](RawChange& r) { r.fields = [=](Writer& out) { headers(out, {{"X-A", "a"}}); }; }},
      {"a header HTTP answers for", [&](RawChange& r) { r.fields = [=](Writer& out) { headers(out, {{"location", "/"}}); }; }},
      {"a header HTTP answers for, taken away", [&](RawChange& r) { r.fields = [=](Writer& out) { headers(out, {{"location", ""}}); }; }},
      {"a header with a line end", [&](RawChange& r) { r.fields = [=](Writer& out) { headers(out, {{"x-a", "a\r\nb"}}); }; }},
      {"a header with a NUL", [&](RawChange& r) { r.fields = [=](Writer& out) { headers(out, {{"x-a", std::string("a\0b", 3)}}); }; }},
      {"more exceptions than bytes",
       [](RawChange& r) {
         r.fields = [](Writer& out) {
           out.u8(2);
           out.u16(UINT16_MAX);
         };
       }},
      {"exceptions out of order",
       [](RawChange& r) {
         r.fields = [](Writer& out) {
           out.u8(2);
           out.u16(2);
           out.string("/b/");
           out.string("/a/");
         };
       }},
      {"a cache policy that inherits",
       [](RawChange& r) {
         r.fields = [](Writer& out) {
           out.u8(3);
           out.u8(0x01);
           out.u32(0);
         };
       }},
  };
  for (const auto& [name, change] : refused) {
    RawChange raw;
    change(raw);
    EXPECT_THROW((void)decode_tenant_change(write(raw)), BadTenant) << name;
  }
}

TEST(NamesTenantChange, RefusesEveryTruncationAndWhatIsPastItsBound) {
  const Bytes whole = encode(sample());
  for (std::size_t size = 0; size < whole.size(); ++size) EXPECT_THROW((void)decode_tenant_change(std::span(whole.data(), size)), BadTenant) << size;
  EXPECT_EQ(tenant_change_max_bytes, dagda::heads::RegisterMap::value_max_bytes);
  EXPECT_THROW((void)decode_tenant_change(Bytes(tenant_change_max_bytes + 1, 0x01)), BadTenant);
}

// "The command refuses what it can see alone to be past a bound."
TEST(NamesTenantChange, WritesNothingNoRecordCouldCarry) {
  const std::vector<std::pair<std::string, std::function<void(TenantChange&)>>> refused = {
      {"nothing", [](TenantChange& c) { c = TenantChange{}; }},
      {"nothing but a base",
       [](TenantChange& c) {
         c = TenantChange{};
         c.base.emplace();
       }},
      {"exceptions to a fallback taken away", [](TenantChange& c) { c.fallback = ""; }},
      {"headers out of order", [](TenantChange& c) { c.headers = {{"referrer-policy", "a"}, {"content-security-policy", "a"}}; }},
      {"a header HTTP answers for", [](TenantChange& c) { c.headers = {{"set-cookie", ""}}; }},
      {"an upper-case header name", [](TenantChange& c) { c.headers = {{"X-Robots-Tag", "a"}}; }},
      {"a content type option but nosniff", [](TenantChange& c) { c.headers = {{"x-content-type-options", "sniff"}}; }},
      {"headers past a record's size",
       [](TenantChange& c) {
         c.headers = {{"content-security-policy", std::string(tenant_max_bytes / 2, 'a')},
                      {"content-security-policy-report-only", std::string(tenant_max_bytes / 2, 'a')}};
       }},
      {"exceptions past a record's size",
       [](TenantChange& c) {
         c.fallback_except.emplace();
         // Each as long as a path may be, ascending, together past what a record holds.
         for (std::size_t one = 0; one <= tenant_change_max_bytes / path_max_bytes; ++one)
           c.fallback_except->push_back("/" + std::to_string(100000 + one) + std::string(path_max_bytes - 7, 'a'));
       }},
  };
  for (const auto& [name, spoil] : refused) {
    TenantChange change = sample();
    spoil(change);
    EXPECT_THROW((void)encode(change), BadTenant) << name;
  }
}

TEST(NamesTenantChange, ChangesOnlyWhatIsNamed) {
  TenantChange change;
  change.headers = {{"content-security-policy", "default-src 'self'"}, {"x-frame-options", "SAMEORIGIN"}, {"x-robots-tag", "noindex"}};
  Tenant expected = standing();
  expected.headers = {
      {"content-security-policy", "default-src 'self'"}, {"referrer-policy", "no-referrer"}, {"x-frame-options", "SAMEORIGIN"}, {"x-robots-tag", "noindex"}};
  EXPECT_EQ(applied(change, standing()), expected);
  EXPECT_EQ(applied(change, expected), expected) << "twice is once";

  change = TenantChange{};
  change.fallback = "/index.html";
  expected = standing();
  expected.fallback = "/index.html";
  EXPECT_EQ(applied(change, standing()), expected) << "its exceptions stay";

  change = TenantChange{};
  change.fallback_except = {"/assets/"};
  change.cache = CachePolicy{.no_cache = true};
  expected = standing();
  expected.fallback_except = {"/assets/"};
  expected.cache = CachePolicy{.no_cache = true};
  EXPECT_EQ(applied(change, standing()), expected);
}

TEST(NamesTenantChange, AnEmptyValueClears) {
  TenantChange change;
  change.fallback = "";
  change.cache = CachePolicy{};
  change.headers = {{"content-security-policy", ""}, {"referrer-policy", ""}};
  Tenant expected = standing();
  expected.fallback.clear();
  expected.fallback_except.clear();
  expected.cache = CachePolicy{};
  expected.headers = {{"x-frame-options", "DENY"}};
  EXPECT_EQ(applied(change, standing()), expected);

  change = TenantChange{};
  change.fallback_except.emplace();
  expected = standing();
  expected.fallback_except.clear();
  EXPECT_EQ(applied(change, standing()), expected);
}

// "A change applied is logged with the names of the fields, never their values."
TEST(NamesTenantChange, NamesItsFieldsAndNotTheirValues) {
  EXPECT_EQ(changed_fields(sample()), "fallback, fallback_except, cache, content-security-policy, referrer-policy");
  EXPECT_EQ(changed_fields(TenantChange{}), "");
  EXPECT_EQ(changed_fields(every_field()),
            "fallback, fallback_except, cache, hosts, durability, entries_max, upload_max, index, content-security-policy, referrer-policy");
}

// "A rerun that finds neither that version nor the wanted record refuses and shows the difference."
TEST(NamesTenantChange, NamesTheFieldsARecordDoesNotHold) {
  EXPECT_EQ(unmet_fields(sample(), standing()), "fallback, fallback_except, cache, content-security-policy, referrer-policy");
  auto tenant = applied(sample(), standing());
  EXPECT_EQ(unmet_fields(sample(), tenant), "");
  tenant.headers = {{"content-security-policy", "a c"}, {"x-frame-options", "DENY"}};
  tenant.entries_max = 5;  // another field's difference is not the change's
  EXPECT_EQ(unmet_fields(sample(), tenant), "content-security-policy");
  tenant.headers = {{"content-security-policy", "a b"}, {"referrer-policy", "no-referrer"}};
  EXPECT_EQ(unmet_fields(sample(), tenant), "referrer-policy") << "to be taken away, and there";
}

TEST(NamesTenantChange, ChangesHostsDurabilityBoundsAndIndex) {
  TenantChange change;
  change.hosts = {"*.acme.org", "acme.net"};
  change.durability = Durability::durable;
  change.entries_max = 7;
  change.upload_max = 9;
  change.index = "";
  Tenant expected = standing();
  expected.hosts = {"*.acme.org", "acme.net"};
  expected.durability = Durability::durable;
  expected.entries_max = 7;
  expected.upload_max = 9;
  expected.index = "";
  EXPECT_EQ(applied(change, standing()), expected);
  EXPECT_EQ(unmet_fields(change, standing()), "hosts, durability, entries_max, upload_max, index");
  EXPECT_EQ(unmet_fields(change, expected), "");
}

// The admin API's PUT: "Change a tenant's settings, given whole; its id and keys are not changed here."
TEST(NamesTenantChange, SettingsGivenWholeNameEverySettingAndKeepTheKeys) {
  Tenant wanted;
  wanted.hosts = {"acme.net"};
  wanted.durability = Durability::durable;
  wanted.entries_max = 5;
  wanted.upload_max = 6;
  wanted.cache = CachePolicy{.no_store = true};
  wanted.index = "home.html";
  wanted.headers = {{"x-frame-options", "SAMEORIGIN"}, {"x-robots-tag", "noindex"}};
  wanted.upload_keys = {UploadKey{"other", {}, "/x/"}};  // not the API's to change: ignored
  const auto change = whole_settings(wanted, standing());
  EXPECT_EQ(changed_fields(change),
            "fallback, fallback_except, cache, hosts, durability, entries_max, upload_max, index, referrer-policy, x-frame-options, x-robots-tag");
  Tenant expected = wanted;
  expected.upload_keys = standing().upload_keys;
  EXPECT_EQ(applied(change, standing()), expected) << "a header not given is taken away";
  EXPECT_EQ(decode_tenant_change(encode(change)), change);
  EXPECT_EQ(unmet_fields(change, expected), "");

  // The same settings again change nothing, and still name every one.
  const auto again = whole_settings(expected, expected);
  EXPECT_EQ(applied(again, expected), expected);
  EXPECT_EQ(unmet_fields(again, expected), "");
  EXPECT_NO_THROW((void)encode(again));
}

// "`tenants.d/<id>.change`, a name no tenant id can have."
TEST(NamesTenantChange, KnowsAChangesFileName) {
  EXPECT_EQ(changed_tenant("acme.change"), "acme");
  EXPECT_FALSE(is_tenant_id("acme.change"));
  for (const char* other : {"acme", ".change", "Acme.change", "a/b.change", "acme.change.change", "acme.changes", "acme.Change", ""})
    EXPECT_EQ(changed_tenant(other), "") << other;
}

}  // namespace
}  // namespace aonbharr::names
