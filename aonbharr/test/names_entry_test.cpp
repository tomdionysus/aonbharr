//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The namespace entry, format 2: TODO/2026-12-07-namespace-and-entries.md, "The entry, format 2",
// byte for byte; every value it does not define refused; one encoding for each entry. Cache-Control
// directives are RFC 9111 5.2.2; the modified bound is RFC 9110 5.6.7's HTTP-date.

#include <gtest/gtest.h>

#include <cstdint>
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aonbharr/names/entry.h"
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

Entry sample() {
  Entry entry;
  entry.content.id = repeat(32, 0x11);
  entry.content.length = 10000;
  entry.content.sha256.fill(0x22);
  entry.media_type = "text/html";
  entry.modified = 1765000000;
  entry.cache.immutable = true;
  entry.cache.max_age = 31536000;
  entry.principal = "key:deploy";
  entry.upload.fill(0x66);
  return entry;
}

// The sample's cache flags sit after format, kind, the id, length, sha256, the media type,
// modified and access.
constexpr std::size_t cache_offset = 1 + 1 + (4 + 32) + 8 + 32 + (4 + 9) + 8 + 1;

TEST(NamesEntry, LaysOutFormatTwoAsTheDesignNoteSays) {
  const std::vector<std::pair<std::string, Bytes>> fields = {
      {"format", {0x02}},
      {"kind: one object", {0x01}},
      {"content id: u32 length, the id", concat({{0x00, 0x00, 0x00, 0x20}, repeat(32, 0x11)})},
      {"length: u64", {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x27, 0x10}},
      {"sha256: raw 32", repeat(32, 0x22)},
      {"media type: u32 length, the text", concat({{0x00, 0x00, 0x00, 0x09}, text("text/html")})},
      {"modified: i64", {0x00, 0x00, 0x00, 0x00, 0x69, 0x33, 0xC3, 0x40}},
      {"access: everyone", {0x00}},
      {"cache flags: immutable, max-age given", {0x18}},
      {"cache max-age: u32", {0x01, 0xE1, 0x33, 0x80}},
      {"gzip: absent", {0x00}},
      {"principal: u32 length, the text", concat({{0x00, 0x00, 0x00, 0x0A}, text("key:deploy")})},
      {"upload id: raw 16", repeat(16, 0x66)},
  };
  Bytes expected;
  for (const auto& [name, bytes] : fields) expected.insert(expected.end(), bytes.begin(), bytes.end());
  EXPECT_EQ(encode(sample()), expected);
  EXPECT_EQ(decode_entry(expected), sample());
}

TEST(NamesEntry, LaysOutTheGzipRepresentation) {
  Entry entry = sample();
  entry.gzip = Representation{repeat(32, 0x44), 3000, {}};
  entry.gzip->sha256.fill(0x55);
  const Bytes tail = concat({{0x01},
                             {0x00, 0x00, 0x00, 0x20},
                             repeat(32, 0x44),
                             {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0B, 0xB8},
                             repeat(32, 0x55),
                             {0x00, 0x00, 0x00, 0x0A},
                             text("key:deploy"),
                             repeat(16, 0x66)});
  const Bytes encoded = encode(entry);
  ASSERT_GT(encoded.size(), cache_offset + 5);
  EXPECT_EQ(Bytes(encoded.begin() + cache_offset + 5, encoded.end()), tail);
  EXPECT_EQ(decode_entry(encoded), entry);
}

TEST(NamesEntry, GivesEachCacheDirectiveItsBit) {
  struct Case {
    CachePolicy policy;
    uint8_t flags;
    uint32_t max_age;
  };
  const std::vector<Case> cases = {
      {{}, 0x00, 0},
      {{.inherit = true}, 0x01, 0},
      {{.no_store = true}, 0x02, 0},
      {{.no_cache = true}, 0x04, 0},
      {{.immutable = true}, 0x08, 0},
      {{.max_age = 0}, 0x10, 0},  // max-age=0 is a directive, not its absence
      {{.no_store = true, .no_cache = true, .immutable = true, .max_age = 60}, 0x1E, 60},
  };
  for (const auto& c : cases) {
    Entry entry = sample();
    entry.cache = c.policy;
    const Bytes encoded = encode(entry);
    ASSERT_GT(encoded.size(), cache_offset + 4);
    EXPECT_EQ(encoded[cache_offset], c.flags);
    EXPECT_EQ(Bytes(encoded.begin() + cache_offset + 1, encoded.begin() + cache_offset + 5),
              (Bytes{static_cast<uint8_t>(c.max_age >> 24), static_cast<uint8_t>(c.max_age >> 16), static_cast<uint8_t>(c.max_age >> 8),
                     static_cast<uint8_t>(c.max_age)}));
    EXPECT_EQ(decode_entry(encoded), entry);
  }
}

TEST(NamesEntry, RoundTripsEverythingItCarries) {
  Entry wide = sample();
  wide.content.id = repeat(48, 0x33);  // Dagda's SHA-384 layout
  wide.gzip = Representation{repeat(48, 0x44), 3000, {}};
  wide.access = Access::authorised;
  wide.cache = {.inherit = true};
  wide.media_type = "text/plain; charset=utf-8";
  wide.principal = std::string(entry_text_max_bytes, 'p');
  // As long as nginx takes a request line by default: a media type with its parameters.
  EXPECT_EQ(entry_text_max_bytes, 8192u);
  EXPECT_EQ(entry_max_bytes, dagda::heads::RegisterMap::value_max_bytes);
  wide.modified = entry_modified_max;
  EXPECT_EQ(decode_entry(encode(wide)), wide);

  Entry least = sample();
  least.media_type = std::string(entry_text_max_bytes, 'm');
  least.modified = 0;
  least.content.length = 0;
  least.cache = {};
  EXPECT_EQ(decode_entry(encode(least)), least);
}

// Every field written as raw values, so each can be set to what format 2 does not define.
struct Raw {
  uint8_t format = 2;
  uint8_t kind = 1;
  Bytes id = repeat(32, 0x11);
  uint64_t length = 10000;
  Bytes sha256 = repeat(32, 0x22);
  std::string media_type = "text/html";
  int64_t modified = 1765000000;
  uint8_t access = 0;
  uint8_t flags = 0x18;
  uint32_t max_age = 31536000;
  uint8_t gzip = 0;
  Bytes gzip_id = repeat(32, 0x44);
  std::string principal = "key:deploy";
  Bytes upload = repeat(16, 0x66);
  Bytes trailing;
};

Bytes write(const Raw& raw) {
  dannan::net::Writer out;
  out.u8(raw.format);
  out.u8(raw.kind);
  out.bytes(raw.id);
  out.u64(raw.length);
  out.raw(raw.sha256);
  out.string(raw.media_type);
  out.i64(raw.modified);
  out.u8(raw.access);
  out.u8(raw.flags);
  out.u32(raw.max_age);
  out.u8(raw.gzip);
  if (raw.gzip != 0) {
    out.bytes(raw.gzip_id);
    out.u64(3000);
    out.raw(repeat(32, 0x55));
  }
  out.string(raw.principal);
  out.raw(raw.upload);
  out.raw(raw.trailing);
  return out.take();
}

TEST(NamesEntry, RefusesWhatFormatTwoDoesNotDefine) {
  ASSERT_EQ(decode_entry(write(Raw{})), sample());
  const std::vector<std::pair<std::string, std::function<void(Raw&)>>> refused = {
      {"format 0", [](Raw& r) { r.format = 0; }},
      {"format 1", [](Raw& r) { r.format = 1; }},
      {"format 3", [](Raw& r) { r.format = 3; }},
      {"kind 0", [](Raw& r) { r.kind = 0; }},
      {"kind 2, a large object, until G1", [](Raw& r) { r.kind = 2; }},
      {"kind 3", [](Raw& r) { r.kind = 3; }},
      {"no content id", [](Raw& r) { r.id = {}; }},
      {"a 31-byte id", [](Raw& r) { r.id = repeat(31, 0x11); }},
      {"a 33-byte id", [](Raw& r) { r.id = repeat(33, 0x11); }},
      {"a 64-byte id", [](Raw& r) { r.id = repeat(64, 0x11); }},
      {"no media type", [](Raw& r) { r.media_type = ""; }},
      {"a media type past its bound", [](Raw& r) { r.media_type = std::string(entry_text_max_bytes + 1, 'm'); }},
      {"CR LF in the media type", [](Raw& r) { r.media_type = "text/html\r\nX: y"; }},
      {"NUL in the media type", [](Raw& r) { r.media_type = std::string("text\0html", 9); }},
      {"DEL in the media type", [](Raw& r) { r.media_type = "text/html\x7f"; }},
      {"non-ASCII in the media type", [](Raw& r) { r.media_type = "text/h\xc3\xa9"; }},
      {"modified before the epoch", [](Raw& r) { r.modified = -1; }},
      {"modified past the last HTTP-date", [](Raw& r) { r.modified = entry_modified_max + 1; }},
      {"access 2", [](Raw& r) { r.access = 2; }},
      {"an unknown cache flag", [](Raw& r) { r.flags = 0x38; }},
      {"the top cache flag", [](Raw& r) { r.flags = 0x80; }},
      {"inherit with a directive", [](Raw& r) { r.flags = 0x09, r.max_age = 0; }},
      {"inherit with max-age", [](Raw& r) { r.flags = 0x11, r.max_age = 0; }},
      {"a max-age without its flag", [](Raw& r) { r.flags = 0x08, r.max_age = 1; }},
      {"gzip 2", [](Raw& r) { r.gzip = 2; }},
      {"a 31-byte gzip id", [](Raw& r) { r.gzip = 1, r.gzip_id = repeat(31, 0x44); }},
      {"a gzip id wider than the content's", [](Raw& r) { r.gzip = 1, r.gzip_id = repeat(48, 0x44); }},
      {"no principal", [](Raw& r) { r.principal = ""; }},
      {"a principal past its bound", [](Raw& r) { r.principal = std::string(entry_text_max_bytes + 1, 'p'); }},
      {"a space in the principal", [](Raw& r) { r.principal = "key deploy"; }},
      {"a control byte in the principal", [](Raw& r) { r.principal = "key:\ndeploy"; }},
      {"an upload id of zeros", [](Raw& r) { r.upload = repeat(16, 0x00); }},
      {"a 15-byte upload id", [](Raw& r) { r.upload = repeat(15, 0x66); }},
      {"a trailing byte", [](Raw& r) { r.trailing = {0x00}; }},
      {"past the bound", [](Raw& r) { r.trailing = repeat(entry_max_bytes, 0x00); }},
  };
  for (const auto& [name, mutate] : refused) {
    Raw raw;
    mutate(raw);
    EXPECT_THROW(decode_entry(write(raw)), BadEntry) << name;
  }
}

TEST(NamesEntry, RefusesEveryTruncation) {
  Raw raw;
  raw.gzip = 1;
  const Bytes whole = write(raw);
  ASSERT_NO_THROW(decode_entry(whole));
  for (std::size_t size = 0; size < whole.size(); ++size) EXPECT_THROW(decode_entry(std::span(whole.data(), size)), BadEntry) << size;
}

TEST(NamesEntry, WritesNothingItCouldNotRead) {
  const std::vector<std::pair<std::string, std::function<void(Entry&)>>> refused = {
      {"no content id", [](Entry& e) { e.content.id = {}; }},
      {"a 31-byte id", [](Entry& e) { e.content.id = repeat(31, 0x11); }},
      {"no media type", [](Entry& e) { e.media_type = ""; }},
      {"a media type past its bound", [](Entry& e) { e.media_type = std::string(entry_text_max_bytes + 1, 'm'); }},
      {"LF in the media type", [](Entry& e) { e.media_type = "text/html\nX: y"; }},
      {"modified before the epoch", [](Entry& e) { e.modified = -1; }},
      {"modified past the last HTTP-date", [](Entry& e) { e.modified = entry_modified_max + 1; }},
      {"access 2", [](Entry& e) { e.access = static_cast<Access>(2); }},
      {"inherit with a directive", [](Entry& e) { e.cache = {.inherit = true, .no_store = true}; }},
      {"inherit with max-age", [](Entry& e) { e.cache = {.inherit = true, .max_age = 0}; }},
      {"a gzip id of another width", [](Entry& e) { e.gzip = Representation{repeat(48, 0x44), 3000, {}}; }},
      {"no principal", [](Entry& e) { e.principal = ""; }},
      {"a space in the principal", [](Entry& e) { e.principal = "key deploy"; }},
      {"an upload id of zeros", [](Entry& e) { e.upload = {}; }},
  };
  for (const auto& [name, mutate] : refused) {
    Entry entry = sample();
    mutate(entry);
    EXPECT_THROW(encode(entry), BadEntry) << name;
  }
}

}  // namespace
}  // namespace aonbharr::names
