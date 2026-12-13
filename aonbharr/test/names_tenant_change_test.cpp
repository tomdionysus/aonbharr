//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The change `aonbharrd set-tenant` leaves, format 1: TODO/2026-12-07-namespace-and-entries.md, "A
// single-page app", "Changing a tenant", byte for byte; every value it does not define refused; one
// encoding for each change. Only what is named changes, an empty value clears it, and clearing the
// fallback clears its exceptions.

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
  change.headers = {{SecurityHeader::content_security_policy, "a b"}, {SecurityHeader::referrer_policy, ""}};
  change.base.emplace().stamp = 0x0102;
  change.base->node.bytes.back() = 0x09;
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
  tenant.headers = {{SecurityHeader::referrer_policy, "no-referrer"}, {SecurityHeader::frame_options, "DENY"}};
  tenant.upload_keys = {UploadKey{"first", {}, "/"}};
  return tenant;
}

TEST(NamesTenantChange, LaysOutFormatOneAsTheDesignNoteSays) {
  const std::vector<std::pair<std::string, Bytes>> fields = {
      {"format", {0x01}},
      {"left: i64 seconds", {0x00, 0x00, 0x00, 0x00, 0x69, 0x3A, 0x0E, 0x80}},
      {"fields: u8 count", {0x06}},
      {"1, fallback", {0x01, 0x00, 0x00, 0x00, 0x0B, '/', 'i', 'n', 'd', 'e', 'x', '.', 'h', 't', 'm', 'l'}},
      {"2, its exceptions: u16 count, strings", {0x02, 0x00, 0x01, 0x00, 0x00, 0x00, 0x08, '/', 'a', 's', 's', 'e', 't', 's', '/'}},
      {"3, cache: flags, u32 max-age", {0x03, 0x14, 0x00, 0x00, 0x00, 0x3C}},
      {"4, base: u64 stamp, the writer's id",
       {0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09}},
      {"16 and header 1", {0x11, 0x00, 0x00, 0x00, 0x03, 'a', ' ', 'b'}},
      {"16 and header 4, taken away", {0x14, 0x00, 0x00, 0x00, 0x00}},
  };
  const Bytes written = encode(sample());
  std::size_t at = 0;
  for (const auto& [name, bytes] : fields) {
    ASSERT_LE(at + bytes.size(), written.size()) << name;
    EXPECT_EQ(Bytes(written.begin() + static_cast<std::ptrdiff_t>(at), written.begin() + static_cast<std::ptrdiff_t>(at + bytes.size())), bytes) << name;
    at += bytes.size();
  }
  EXPECT_EQ(at, written.size());
  EXPECT_EQ(decode_tenant_change(written), sample());
}

TEST(NamesTenantChange, RoundTripsEachFieldAlone) {
  const std::vector<std::function<void(TenantChange&)>> alone = {
      [](TenantChange& c) { c.fallback = ""; },
      [](TenantChange& c) { c.fallback = "/" + std::string(path_max_bytes - 1, 'f'); },
      [](TenantChange& c) { c.fallback_except.emplace(); },
      [](TenantChange& c) { c.fallback_except = {"/a/", "/b"}; },
      [](TenantChange& c) { c.cache = CachePolicy{}; },
      [](TenantChange& c) { c.cache = CachePolicy{.no_store = true}; },
      [](TenantChange& c) { c.headers = {{SecurityHeader::resource_policy, "same-origin"}}; },
      [](TenantChange& c) { c.headers = {{SecurityHeader::content_security_policy, std::string(header_value_max_bytes, 'a')}}; },
      [](TenantChange& c) { c.headers = {{SecurityHeader::content_security_policy, ""}}; },
  };
  for (std::size_t i = 0; i < alone.size(); ++i) {
    TenantChange change;
    alone[i](change);
    EXPECT_EQ(decode_tenant_change(encode(change)), change) << i;
  }
}

struct RawChange {
  uint8_t format = 1;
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

TEST(NamesTenantChange, RefusesWhatFormatOneDoesNotDefine) {
  ASSERT_NO_THROW((void)decode_tenant_change(write(RawChange{})));
  const auto header = [](dannan::net::Writer& out, uint8_t field, const std::string& value) {
    out.u8(field);
    out.string(value);
  };
  using dannan::net::Writer;
  const std::vector<std::pair<std::string, std::function<void(RawChange&)>>> refused = {
      {"format 0", [](RawChange& r) { r.format = 0; }},
      {"format 2", [](RawChange& r) { r.format = 2; }},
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
           out.u64(7);
           out.fixed(dannan::identity::NodeId{}.bytes);
         };
       }},
      {"field 5", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 5, "a"); }; }},
      {"field 16, which is no header", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 16, "a"); }; }},
      {"field 27, past the headers", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 27, "a"); }; }},
      {"field 27 taken away", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 27, ""); }; }},
      {"a field twice",
       [&](RawChange& r) {
         r.count = 2;
         r.fields = [=](Writer& out) {
           header(out, 17, "a");
           header(out, 17, "a");
         };
       }},
      {"fields out of order",
       [&](RawChange& r) {
         r.count = 2;
         r.fields = [=](Writer& out) {
           header(out, 17, "a");
           header(out, 1, "/index.html");
         };
       }},
      {"a fallback that is a directory", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 1, "/app/"); }; }},
      {"a header with a line end", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 17, "a\r\nb"); }; }},
      {"a 4097-byte header", [&](RawChange& r) { r.fields = [=](Writer& out) { header(out, 17, std::string(header_value_max_bytes + 1, 'a')); }; }},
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
      {"headers out of order", [](TenantChange& c) { c.headers = {{SecurityHeader::referrer_policy, "a"}, {SecurityHeader::content_security_policy, "a"}}; }},
      {"an unknown header", [](TenantChange& c) { c.headers = {{static_cast<SecurityHeader>(11), ""}}; }},
      {"a content type option but nosniff", [](TenantChange& c) { c.headers = {{SecurityHeader::content_type_options, "sniff"}}; }},
      {"headers past 8 KiB together",
       [](TenantChange& c) {
         c.headers = {{SecurityHeader::content_security_policy, std::string(header_value_max_bytes, 'a')},
                      {SecurityHeader::content_security_policy_report_only, std::string(header_value_max_bytes, 'a')}};
       }},
      {"exceptions past a record's size",
       [](TenantChange& c) {
         c.fallback_except.emplace();
         for (char one = 'a'; one < 'a' + 17; ++one) c.fallback_except->push_back("/" + std::string(1000, one));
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
  change.headers = {{SecurityHeader::content_security_policy, "default-src 'self'"}, {SecurityHeader::frame_options, "SAMEORIGIN"}};
  Tenant expected = standing();
  expected.headers = {{SecurityHeader::content_security_policy, "default-src 'self'"},
                      {SecurityHeader::referrer_policy, "no-referrer"},
                      {SecurityHeader::frame_options, "SAMEORIGIN"}};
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
  change.headers = {{SecurityHeader::content_security_policy, ""}, {SecurityHeader::referrer_policy, ""}};
  Tenant expected = standing();
  expected.fallback.clear();
  expected.fallback_except.clear();
  expected.cache = CachePolicy{};
  expected.headers = {{SecurityHeader::frame_options, "DENY"}};
  EXPECT_EQ(applied(change, standing()), expected);

  change = TenantChange{};
  change.fallback_except.emplace();
  expected = standing();
  expected.fallback_except.clear();
  EXPECT_EQ(applied(change, standing()), expected);
}

// "A change applied is logged with the names of the fields, never their values."
TEST(NamesTenantChange, NamesItsFieldsAndNotTheirValues) {
  EXPECT_EQ(changed_fields(sample()), "fallback, fallback_except, cache, Content-Security-Policy, Referrer-Policy");
  EXPECT_EQ(changed_fields(TenantChange{}), "");
}

// "A rerun that finds neither that version nor the wanted record refuses and shows the difference."
TEST(NamesTenantChange, NamesTheFieldsARecordDoesNotHold) {
  EXPECT_EQ(unmet_fields(sample(), standing()), "fallback, fallback_except, cache, Content-Security-Policy, Referrer-Policy");
  auto tenant = applied(sample(), standing());
  EXPECT_EQ(unmet_fields(sample(), tenant), "");
  tenant.headers = {{SecurityHeader::content_security_policy, "a c"}, {SecurityHeader::frame_options, "DENY"}};
  tenant.entries_max = 5;  // another field's difference is not the change's
  EXPECT_EQ(unmet_fields(sample(), tenant), "Content-Security-Policy");
  tenant.headers = {{SecurityHeader::content_security_policy, "a b"}, {SecurityHeader::referrer_policy, "no-referrer"}};
  EXPECT_EQ(unmet_fields(sample(), tenant), "Referrer-Policy") << "to be taken away, and there";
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
