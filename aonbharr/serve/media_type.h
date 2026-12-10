//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <string_view>

// The grammar of an upload's Content-Type (RFC 9110 8.3.1), checked before the upload is taken: what
// is stored is sent back on every read, so a client is never handed a type it cannot parse.

namespace aonbharr::serve {

// Whether `text` is one media type, with its parameters: `type/subtype *( OWS ";" OWS [ name=value ] )`,
// a value being a token or a quoted string of ASCII. Nothing before it or after.
bool is_media_type(std::string_view text);

}  // namespace aonbharr::serve
