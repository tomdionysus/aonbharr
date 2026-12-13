//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The digest a client sends with an upload: RFC 9530 2 (Content-Digest), its syntax in RFC 9651
// 3.2, 3.3.5 and 4.2 (a dictionary of byte sequences), RFC 9110 5.3 (a field's lines combined), and
// RFC 3230 4.3.2 (the Digest it replaced). Specification 5.4: a PUT is checked against either.

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/serve/digest.h"
#include "dannan/encoding/base.h"

namespace aonbharr::serve {
namespace {

// The JSON text {"hello": "world"} and a line feed, as in RFC 9530's examples.
constexpr std::string_view hello = "RK/0qy18MlBSVnWgjwz6lZEWjP/lF5HF9bvEF8FabDg=";
constexpr std::string_view hello_hex = "44aff4ab2d7c3250525675a08f0cfa9591168cffe51791c5f5bbc417c15a6c38";
// The empty content.
constexpr std::string_view empty = "47DEQpj8HBSa+/TImW+5JCeuQeRkm5NMpJWZG3hSuFU=";

std::string sf(std::string_view base64, std::string_view key = "sha-256") { return std::string(key) + "=:" + std::string(base64) + ":"; }
std::string old(std::string_view base64, std::string_view name = "sha-256") { return std::string(name) + "=" + std::string(base64); }

void expect_hello(const AskedDigest& asked) {
  EXPECT_EQ(asked.refused, "");
  ASSERT_TRUE(asked.sha256);
  EXPECT_EQ(dannan::encoding::hex(asked.sha256->bytes), hello_hex);
}
void expect_nothing_asked(const AskedDigest& asked) { EXPECT_EQ(asked, AskedDigest{}); }
void expect_refused(const AskedDigest& asked) {
  EXPECT_NE(asked.refused, "");
  EXPECT_FALSE(asked.sha256) << "a refused field gives no digest";
}

TEST(ServeDigest, NoFieldAsksForNoCheck) { expect_nothing_asked(read_digest({}, {})); }

TEST(ServeDigest, AContentDigestIsRead) { expect_hello(read_digest({sf(hello)}, {})); }

TEST(ServeDigest, AnotherAlgorithmIsReadPast) {
  const std::string sha512 = sf("AAAA", "sha-512");
  expect_hello(read_digest({sha512 + ", " + sf(hello)}, {}));
  expect_hello(read_digest({sf(hello) + "," + sha512}, {}));
  expect_nothing_asked(read_digest({sha512}, {}));
  expect_nothing_asked(read_digest({sf("AAAA", "*x_1-2.3*")}, {}));
}

TEST(ServeDigest, LinesOfOneFieldAreCombinedInOrder) { expect_hello(read_digest({sf("AAAA", "sha-512"), sf(empty), sf(hello)}, {})); }

// RFC 9651 4.2: spaces around the whole; 4.2.2: spaces and tabs around a comma.
TEST(ServeDigest, WhitespaceIsTakenOnlyWhereTheSyntaxHasIt) {
  expect_hello(read_digest({"  " + sf("AAAA", "sha-512") + " \t,\t " + sf(hello) + "  "}, {}));
  const std::string value(hello);
  for (const std::string& field :
       std::vector<std::string>{"sha-256 =:" + value + ":", "sha-256= :" + value + ":", "sha-256=: " + value + ":", "\t" + sf(hello)}) {
    SCOPED_TRACE(field);
    expect_refused(read_digest({field}, {}));
  }
}

// RFC 9651 4.2.2: of one key twice, the last is the value.
TEST(ServeDigest, OfOneKeyTwiceTheLastIsTaken) { expect_hello(read_digest({sf(empty) + ", " + sf(hello)}, {})); }

// RFC 9651 4.2.7: a parser should take a byte sequence without its padding.
TEST(ServeDigest, PaddingMayBeLeftOut) { expect_hello(read_digest({sf(hello.substr(0, hello.size() - 1))}, {})); }

TEST(ServeDigest, AFieldThatIsNotADictionaryOfByteSequencesIsRefused) {
  const std::string good = sf(hello);
  const std::string value(hello);
  const std::vector<std::string> fields = {
      good + ",",                                                // a trailing comma
      good + ", ," + good,                                       // an empty member
      "," + good,                                                // one at the start
      good + " " + good,                                         // no comma
      "sha-256",                                                 // a key alone is the boolean true
      "sha-256=",                                                // no value
      "sha-256=" + value,                                        // the old Digest's form
      "sha-256=\"" + value + "\"",                               // a string
      "sha-256=1",                                               // an integer
      "sha-512=?1",                                              // a boolean, of an algorithm read past
      "sha-256=(:" + value + ":)",                               // an inner list
      "sha-256=:" + value,                                       // not ended
      "sha-256=:",                                               // nor here
      "SHA-256=:" + value + ":",                                 // a key is lower case
      "256=:" + value + ":",                                     // and starts with a letter or an asterisk
      "=:" + value + ":",                                        // and is there
      good + ";a=1",                                             // a parameter
      "sha-512=:AA*A:",                                          // outside the alphabet
      "sha-512=:AA AA:",                                         // a space inside
      "sha-512=:AA=A:",                                          // padding inside
      "sha-512=:A:",                                             // too short for a byte
      "sha-256=:RK_0qy18MlBSVnWgjwz6lZEWjP_lF5HF9bvEF8FabDg=:",  // base64url
      good + std::string(1, '\0'),                               // a byte after it
  };
  for (const std::string& field : fields) {
    SCOPED_TRACE(field);
    expect_refused(read_digest({field}, {}));
  }
}

TEST(ServeDigest, ASha256OfAnotherLengthIsRefused) {
  for (const std::string& value : std::vector<std::string>{"", "AAAA", std::string(44, 'A')}) {  // 0, 3 and 33 bytes
    SCOPED_TRACE(value);
    expect_refused(read_digest({sf(value)}, {}));
    expect_refused(read_digest({}, {old(value)}));
  }
}

// One wrong member refuses the field, the good one beside it included: nothing is half read.
TEST(ServeDigest, AWrongMemberRefusesTheWholeField) {
  expect_refused(read_digest({"sha-512=x, " + sf(hello)}, {}));
  expect_refused(read_digest({sf(hello), "sha-512=x"}, {}));
}

TEST(ServeDigest, AFieldPastItsBoundIsRefusedAndOneAtItIsRead) {
  // As long as nginx takes one request header line by default.
  EXPECT_EQ(digest_field_max_bytes, 8192u);
  const std::string rest = ", " + sf(hello);
  const std::string filler = std::string(digest_field_max_bytes - rest.size() - 3, 'a') + "=::";
  ASSERT_EQ((filler + rest).size(), digest_field_max_bytes);
  expect_hello(read_digest({filler + rest}, {}));
  expect_refused(read_digest({"a" + filler + rest}, {}));
  // The lines count together.
  expect_refused(read_digest({filler, sf(hello), sf(hello)}, {}));
}

// RFC 3230 4.1.1: an algorithm's name is compared without case; 4.3.2: a list of name=value.
TEST(ServeDigest, TheOldDigestIsRead) {
  expect_hello(read_digest({}, {old(hello)}));
  expect_hello(read_digest({}, {old(hello, "SHA-256")}));
  expect_hello(read_digest({}, {"MD5=HUXZLQLMuI/KZ5KDcJPcOA==, " + old(hello, "SHA-256") + ",UNIXsum=30637"}));
  expect_hello(read_digest({}, {"MD5=HUXZLQLMuI/KZ5KDcJPcOA==", old(hello)}));
  expect_nothing_asked(read_digest({}, {"UNIXsum=30637"}));
}

// RFC 9110 5.6.1.2: a recipient reads past a list's empty elements.
TEST(ServeDigest, AnOldDigestsEmptyElementsAreReadPast) {
  expect_hello(read_digest({}, {old(hello) + ","}));
  expect_hello(read_digest({}, {", ,\t" + old(hello)}));
  expect_nothing_asked(read_digest({}, {""}));
}

TEST(ServeDigest, AnOldDigestThatIsNotOneIsRefused) {
  const std::string good = old(hello);
  for (const std::string& field : std::vector<std::string>{"sha-256", "sha-256=", "=" + std::string(hello), sf(hello), good + ";q=1",
                                                           "sha-256=" + std::string(hello_hex), good + " " + good, "sha 256=AAAA"}) {
    SCOPED_TRACE(field);
    expect_refused(read_digest({}, {field}));
  }
  // One algorithm twice with two values: RFC 3230 gives no rule to choose by.
  expect_refused(read_digest({}, {good + ", " + old(empty)}));
  expect_hello(read_digest({}, {good + ", " + good}));
  expect_refused(read_digest({}, {"a=" + std::string(digest_field_max_bytes, 'a')}));
}

TEST(ServeDigest, BothFieldsMustAgree) {
  expect_hello(read_digest({sf(hello)}, {old(hello)}));
  expect_hello(read_digest({sf("AAAA", "sha-512")}, {old(hello)}));
  expect_refused(read_digest({sf(hello)}, {old(empty)}));
  expect_refused(read_digest({sf(hello)}, {"sha-256"}));
  expect_refused(read_digest({"sha-256"}, {old(hello)}));
}

// The refusal is put in the answer, so it carries nothing of the client's.
TEST(ServeDigest, ARefusalRepeatsNothingSent) {
  for (const AskedDigest& asked : {read_digest({"sha-512=marker"}, {}), read_digest({"marker=1"}, {}), read_digest({}, {"marker"})}) {
    expect_refused(asked);
    EXPECT_EQ(asked.refused.find("marker"), std::string::npos) << asked.refused;
  }
}

}  // namespace
}  // namespace aonbharr::serve
