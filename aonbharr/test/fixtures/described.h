//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Whether an answer is what an OpenAPI document says it is: the references of a document followed, and a
// value judged by a schema in the keywords aonbharr/admin/openapi.json is written in (JSON Schema 2020-12:
// $ref, oneOf, type, enum, pattern, minimum, required, properties, additionalProperties, items). A keyword
// not known here is a fault itself, so that the document cannot say what nothing checks.

#include <cstddef>
#include <regex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/test/fixtures/keys.h"
#include "aonbharr/test/fixtures/serving.h"

namespace aonbharr::serve::test {

// What `reference` names within `document`, or null: "#/" and names joined by '/' (RFC 6901, none escaped here).
inline const json::value* named_by(const json::object& document, const std::string& reference) {
  if (!reference.starts_with("#/")) return nullptr;
  const json::object* at = &document;
  for (std::size_t from = 2;;) {
    const auto slash = reference.find('/', from);
    const auto* found = at->if_contains(reference.substr(from, slash - from));
    if (!found || slash == std::string::npos) return found;
    if (!found->is_object()) return nullptr;
    at = &found->as_object();
    from = slash + 1;
  }
}

inline bool is_of_type(const json::value& value, const std::string& type) {
  if (type == "object") return value.is_object();
  if (type == "array") return value.is_array();
  if (type == "string") return value.is_string();
  if (type == "boolean") return value.is_bool();
  if (type == "null") return value.is_null();
  if (type == "integer") return value.is_int64() || value.is_uint64();
  return false;
}

// Every way `value` is not what `schema`, a part of `document`, says; none when it is.
inline std::vector<std::string> faults(const json::object& document, const json::object& schema, const json::value& value, const std::string& at) {
  std::vector<std::string> out;
  const auto also = [&](const json::value& part, const json::value& of, const std::string& where) {
    for (auto& each : faults(document, part.as_object(), of, where)) out.push_back(std::move(each));
  };
  const std::set<std::string> known{"$ref",  "oneOf",      "type", "enum", "pattern", "minimum", "required", "properties", "additionalProperties",
                                    "items", "description"};
  for (const auto& [keyword, unused] : schema)
    if (!known.contains(std::string(keyword))) out.push_back(at + ": the schema says " + std::string(keyword) + ", which nothing checks");

  if (const auto* reference = schema.if_contains("$ref")) {
    const std::string name(reference->as_string());
    const auto* found = named_by(document, name);
    if (!found || !found->is_object()) return {at + ": " + name + " names nothing in the document"};
    also(*found, value, at);
  }
  if (const auto* shapes = schema.if_contains("oneOf")) {
    std::size_t fitting = 0;
    std::string why;
    for (const auto& shape : shapes->as_array()) {
      const auto found = faults(document, shape.as_object(), value, at);
      if (found.empty()) ++fitting;
      for (const auto& each : found) why += "; " + each;
    }
    if (fitting != 1) out.push_back(at + ": fits " + std::to_string(fitting) + " of its shapes, not one" + why);
  }
  if (const auto* type = schema.if_contains("type")) {
    bool fits = false;
    if (type->is_array())
      for (const auto& each : type->as_array()) fits = fits || is_of_type(value, std::string(each.as_string()));
    else
      fits = is_of_type(value, std::string(type->as_string()));
    if (!fits) {
      out.push_back(at + ": not of its type");
      return out;
    }
  }
  if (const auto* listed = schema.if_contains("enum")) {
    bool found = false;
    for (const auto& each : listed->as_array()) found = found || each == value;
    if (!found) out.push_back(at + ": not one of its values");
  }
  if (const auto* pattern = schema.if_contains("pattern"); pattern && value.is_string())
    if (!std::regex_search(std::string(value.as_string()), std::regex(std::string(pattern->as_string())))) out.push_back(at + ": not of its pattern");
  if (const auto* least = schema.if_contains("minimum"); least && value.is_int64())
    if (value.as_int64() < least->to_number<int64_t>()) out.push_back(at + ": less than its least");

  if (value.is_object()) {
    const auto& whole = value.as_object();
    if (const auto* required = schema.if_contains("required"))
      for (const auto& name : required->as_array())
        if (!whole.contains(name.as_string())) out.push_back(at + ": lacks " + std::string(name.as_string()));
    const auto* properties = schema.if_contains("properties");
    const auto* others = schema.if_contains("additionalProperties");
    for (const auto& [name, each] : whole) {
      const auto where = at + "." + std::string(name);
      const auto* own = properties ? properties->as_object().if_contains(name) : nullptr;
      if (own)
        also(*own, each, where);
      else if (others && others->is_object())
        also(*others, each, where);
      else if (others && others->is_bool() && !others->as_bool())
        out.push_back(where + ": not in the document");
    }
  }
  if (const auto* items = schema.if_contains("items"); items && value.is_array())
    for (std::size_t index = 0; index < value.as_array().size(); ++index) also(*items, value.as_array().at(index), at + "[" + std::to_string(index) + "]");
  return out;
}

// Expects `got` to be the answer the document promises of `method` on `path` for its status: a body of the schema
// given, or none where none is, with an ETag only where one is described and Tir-Spread only where it may be.
inline void expect_described(const json::object& document, const std::string& path, const std::string& method, const Answer& got) {
  const auto what = method + " " + path + " " + std::to_string(got.result_int());
  const auto& responses = document.at("paths").at(path).at(method).at("responses").as_object();
  const auto* response = responses.if_contains(std::to_string(got.result_int()));
  if (!response) response = responses.if_contains("default");
  ASSERT_TRUE(response) << what << " is not in the document";
  if (const auto* reference = response->as_object().if_contains("$ref")) response = named_by(document, std::string(reference->as_string()));
  ASSERT_TRUE(response) << what << " refers to nothing";

  const auto* headers = response->as_object().if_contains("headers");
  for (const std::string name : {"ETag", "Tir-Spread"})
    if (!got[name].empty()) {
      EXPECT_TRUE(headers && headers->as_object().contains(name)) << what << " does not describe " << name;
    }

  const auto* content = response->as_object().if_contains("content");
  if (!content) {
    EXPECT_EQ(got.body(), "") << what;
    return;
  }
  const auto& schema = content->at("application/json").at("schema").as_object();
  for (const auto& fault : faults(document, schema, json::value(object_of(got)), "the body")) ADD_FAILURE() << what << ": " << fault;
}

}  // namespace aonbharr::serve::test
