//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// RFC 9110 8.3.1: media-type = type "/" subtype parameters, with 5.6.2 (tokens), 5.6.4 (quoted
// strings) and 5.6.6 (parameters: no space about the "=", an empty one allowed).

#include <gtest/gtest.h>

#include <string>

#include "aonbharr/serve/media_type.h"

namespace aonbharr::serve {
namespace {

TEST(ServeMediaType, ATypeWithOrWithoutParametersIsOne) {
  for (const std::string text :
       {"text/plain", "application/vnd.debian.binary-package", "image/svg+xml", "text/html;charset=utf-8", "Text/HTML;Charset=\"utf-8\"",
        "text/html; charset=\"utf-8\"", "text/plain \t;\t a=b ; c=d", "text/plain;", "text/plain;;a=b; ", "a/b;c=\"\"", "a/b;c=\"x; y=\\\"z\\\\\"", "!#$/%&'"})
    EXPECT_TRUE(is_media_type(text)) << text;
}

TEST(ServeMediaType, AnythingElseIsNot) {
  for (const std::string text : {"",
                                 "nonsense",
                                 "/",
                                 "text/",
                                 "/plain",
                                 "text /plain",
                                 "text/ plain",
                                 "text/plain/x",
                                 " text/plain",
                                 "text/plain ",
                                 "text/plain, text/html",
                                 "text/plain charset=utf-8",
                                 "text/plain;charset",
                                 "text/plain;=utf-8",
                                 "text/plain;charset=",
                                 "text/plain;charset =utf-8",
                                 "text/plain;charset= utf-8",
                                 "text/plain;a=b c",
                                 "a/b;c=\"open",
                                 "a/b;c=\"open\\\"",
                                 "a/b;c=\"open\\",
                                 "a/b;c=\"x\"y",
                                 "a/b;c=\"\x01\"",
                                 "a/b;c=\"\xc3\xa9\"",
                                 "t\xc3\xa9/x",
                                 "a/b\r\nX: y"})
    EXPECT_FALSE(is_media_type(text)) << text;
  EXPECT_FALSE(is_media_type(std::string_view("a\0/b", 4)));
  EXPECT_FALSE(is_media_type(std::string_view("a/b\0", 4)));
}

}  // namespace
}  // namespace aonbharr::serve
