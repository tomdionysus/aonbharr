//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// A tenant as the admin API's JSON carries it (openapi.json: Tenant, NewTenant, TenantSettings), and the
// answers and request fields its tenant routes share.

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "aonbharr/names/tenant.h"
#include "dannan/admin/api.h"
#include "dannan/json/json.h"

namespace aonbharr::serve {

// A 503 of ours says when to ask again.
void refuse_for_now(dannan::admin::Call& call, const dannan::admin::Code& code, const std::string& message);

dannan::http::Headers tagged(std::string tag);

// An upload key by its id and scope, never its verifier.
dannan::json::object tenant_json(const std::string& id, const names::Tenant& tenant);

// The tenant's version, strong (RFC 9110 8.8.3): the digest of its record, which changes with
// anything the tenant answers with.
std::string tenant_tag(const names::Tenant& tenant);

// A body that is not the contract's NewTenant or TenantSettings, or a field of tags that is no list of them.
struct BadBody : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// The fields of a write's body, `called` the one that says which tenant (empty: none), for the kit to refuse any other and a missing one. Their kinds are
// tenant_of's to check, which says what each is.
std::vector<dannan::admin::Call::Field> tenant_body_fields(std::string_view called);
// Throws BadBody when `name` is missing or no string.
std::string text_of(const dannan::json::object& body, std::string_view name);
// The tenant a body of tenant_body_fields() asks for. Its keys are not given here. Throws BadBody.
names::Tenant tenant_of(const dannan::json::object& body, std::size_t cache_bytes);

// The tags an If-Match field lists (RFC 9110 13.1.1), or nothing for `*`; a weak one is kept with its
// prefix, so it never equals a strong tag. Throws BadBody when the field is no list of tags.
std::optional<std::vector<std::string>> if_match_tags(const std::vector<std::string_view>& lines);

}  // namespace aonbharr::serve
