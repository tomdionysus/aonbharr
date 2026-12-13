//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/paths_api.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "aonbharr/names/route.h"
#include "aonbharr/serve/listing_query.h"
#include "aonbharr/serve/request.h"
#include "aonbharr/serve/upload_key.h"
#include "aonbharr/version.h"
#include "dannan/contract/thread_safety.h"
#include "dannan/encoding/base.h"

namespace aonbharr::serve {

namespace {

namespace asio = boost::asio;
namespace json = dannan::json;
using dannan::http::Exchange;
using dannan::http::Status;
using dannan::http::Verb;
using Field = boost::beast::http::field;
using ExchangePtr = std::shared_ptr<Exchange>;

constexpr std::string_view document_text = R"json({
  "openapi": "3.1.0",
  "info": {
    "title": "Aonbharr",
    "description": "The operations API of the file server: a tenant's paths, listed.",
    "license": {"name": "GPL-3.0", "identifier": "GPL-3.0-only"}
  },
  "paths": {
    "/api/v1/openapi.json": {
      "get": {
        "operationId": "getDocument",
        "summary": "This document",
        "security": [],
        "responses": {"200": {"description": "The document", "content": {"application/json": {"schema": {"type": "object"}}}}}
      }
    },
    "/api/v1/tenants/{tenant}/paths": {
      "get": {
        "operationId": "listPaths",
        "summary": "A page of a tenant's paths, in the order of their bytes",
        "security": [{"uploadKey": []}],
        "parameters": [
          {"name": "tenant", "in": "path", "required": true, "description": "The tenant's id", "schema": {"type": "string", "pattern": "^[a-z0-9-]{1,63}$"}},
          {"name": "under", "in": "query", "description": "The path of the directory to list, ending in a slash; the key's scope must cover it", "schema": {"type": "string", "default": "/"}},
          {"name": "after", "in": "query", "description": "The next of the page before this one, under the same directory", "schema": {"type": "string"}}
        ],
        "responses": {
          "200": {"description": "A page; the listing is whole when it has no next", "content": {"application/json": {"schema": {"$ref": "#/components/schemas/Listing"}}}},
          "400": {"description": "A query or a credential not understood"},
          "401": {"description": "No key, or one that opens nothing of this tenant; also a tenant that is not there"},
          "403": {"description": "The key's scope does not cover the directory"},
          "503": {"description": "The paths cannot be read here now; Retry-After says when to ask again"}
        }
      }
    }
  },
  "components": {
    "securitySchemes": {
      "uploadKey": {"type": "http", "scheme": "bearer", "description": "One of the tenant's upload keys"}
    },
    "schemas": {
      "Listing": {
        "type": "object",
        "required": ["tenant", "under", "paths"],
        "properties": {
          "tenant": {"type": "string"},
          "under": {"type": "string", "description": "The directory listed, in normal form"},
          "paths": {"type": "array", "items": {"$ref": "#/components/schemas/Path"}, "description": "May be empty though there is a next"},
          "next": {"type": "string", "description": "Opaque; the after of the next page"}
        }
      },
      "Path": {
        "type": "object",
        "required": ["path", "version"],
        "properties": {
          "path": {"type": "string", "description": "In normal form, escaped as in a URL"},
          "version": {"$ref": "#/components/schemas/Version"},
          "length": {"type": "integer", "minimum": 0},
          "sha256": {"type": "string", "pattern": "^[0-9a-f]{64}$"},
          "media_type": {"type": "string"},
          "modified": {"type": "integer", "description": "Seconds since 1970-01-01T00:00:00Z"},
          "access": {"type": "string", "enum": ["everyone", "authorised"]},
          "principal": {"type": "string", "description": "Who uploaded it"},
          "unreadable": {"type": "string", "description": "Why what is stored at the path is not a file; then only the path and the version are given"}
        }
      },
      "Version": {
        "type": "object",
        "required": ["stamp", "node"],
        "properties": {
          "stamp": {"type": "string", "pattern": "^[0-9]+$", "description": "A string, as it is past the whole numbers a JSON reader keeps exactly"},
          "node": {"type": "string"}
        }
      }
    }
  }
})json";

json::object described(const names::ListedPath& listed) {
  json::object out{{"path", listed.path}, {"version", version_of(listed.version)}};
  if (!listed.entry) {
    out["unreadable"] = listed.why;
    return out;
  }
  const auto& entry = *listed.entry;
  out["length"] = entry.content.length;
  out["sha256"] = dannan::encoding::hex(entry.content.sha256);
  out["media_type"] = entry.media_type;
  out["modified"] = entry.modified;
  out["access"] = entry.access == names::Access::everyone ? "everyone" : "authorised";
  out["principal"] = entry.principal;
  return out;
}

}  // namespace

json::object paths_api_document() {
  auto out = json::parse(document_text).value().as_object();
  out.at("info").as_object()["version"] = aonbharr::version;
  return out;
}

// A request's completion holds the core, so each exchange is answered whatever becomes of the API.
// The namespace is called with the lock held, so that it is not called once stop() has returned; the
// call waits on nothing.
struct PathsApi::Core : std::enable_shared_from_this<Core> {
  Core(names::Namespace& namespace_, CurrentTenants current, asio::any_io_executor on, dannan::status::ScopedLogger logger)
      : names(namespace_), tenants(std::move(current)), executor(std::move(on)), log(std::move(logger)) {}

  names::Namespace& names;
  const CurrentTenants tenants;
  const asio::any_io_executor executor;
  const dannan::status::ScopedLogger log;

  dannan::contract::Mutex mutex;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;

  template <class Call>
  bool unless_stopped(Call&& call) {
    dannan::contract::Lock lock(mutex);
    if (stopped) return false;
    call();
    return true;
  }

  // A tenant that is not there is checked as one with no keys, under an id that has none, so that it
  // costs and answers what a wrong key does.
  static KeyCheck check(const dannan::http::Request& head, const names::Tenants& all, const std::string& tenant, const std::string& under) {
    const auto authorization = lines(head, Field::authorization);
    const auto found = all.records.find(tenant);
    return found != all.records.end() ? check_upload_key(authorization, found->first, found->second, under)
                                      : check_upload_key(authorization, "nobody", names::Tenant{}, under);
  }

  void list(const ExchangePtr& exchange) {
    std::shared_ptr<const names::Tenants> all;
    if (!unless_stopped([&] { all = tenants(); })) return try_again(*exchange, "the server is stopping");
    if (!all) return try_again(*exchange, "the server is starting");

    ListingQuery query;
    try {
      query = read_listing_query(exchange->query());
    } catch (const BadQuery& why) {
      return refuse(*exchange, Status::bad_request, why.what());
    }
    const auto tenant = exchange->parameters().at("tenant");
    if (const auto key = check(exchange->head(), *all, tenant, query.under); key.end != KeyEnd::granted) return exchange->respond(key_refused(key.end));

    const bool asking = unless_stopped([&] {
      names.list(tenant, query.under, {query.after}, executor,
                 [self = shared_from_this(), exchange, tenant, under = query.under](names::Listing got) { self->listed(exchange, tenant, under, got); });
    });
    if (!asking) try_again(*exchange, "the server is stopping");
  }

  void listed(const ExchangePtr& exchange, const std::string& tenant, const std::string& under, const names::Listing& got) const {
    const bool whole = got.page.complete();
    // A page that stopped before its first key has no place to go on from.
    if (!got.finished || (!whole && !got.page.next.after)) {
      log.warn(tenant + ": its paths were not listed: " + (got.why.empty() ? "the deadline passed" : got.why));
      return try_again(*exchange, "the paths cannot be listed now");
    }
    json::array paths;
    paths.reserve(got.page.items.size());
    for (const auto& item : got.page.items) paths.push_back(described(item));
    json::object out{{"tenant", tenant}, {"under", under}, {"paths", std::move(paths)}};
    if (!whole) out["next"] = listing_cursor(*got.page.next.after);

    dannan::http::Response answer;
    answer.status = Status::ok;
    answer.headers.set(Field::content_type, "application/json");
    answer.headers.set(Field::cache_control, "no-store");
    answer.body = boost::json::serialize(out);
    exchange->respond(std::move(answer));
  }
};

PathsApi::PathsApi(names::Namespace& names, CurrentTenants tenants, asio::any_io_executor executor, dannan::status::ScopedLogger log)
    : _core(std::make_shared<Core>(names, std::move(tenants), std::move(executor), std::move(log))) {}

PathsApi::~PathsApi() { stop(); }

void PathsApi::add_routes(dannan::http::Router& router) {
  for (const auto verb : {Verb::get, Verb::head}) {
    router.add(verb, "/api/v1/tenants/{tenant}/paths", [core = _core](ExchangePtr exchange) { core->list(exchange); });
    router.add(verb, "/api/v1/openapi.json", [](ExchangePtr exchange) { exchange->respond_json(Status::ok, paths_api_document()); });
  }
}

void PathsApi::stop() {
  dannan::contract::Lock lock(_core->mutex);
  _core->stopped = true;
}

}  // namespace aonbharr::serve
