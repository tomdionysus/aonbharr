//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/admin_api.h"

#include <algorithm>
#include <utility>

#include "aonbharr/admin_document.h"
#include "aonbharr/serve/request.h"
#include "aonbharr/version.h"
#include "dannan/contract/thread_safety.h"
#include "dannan/encoding/base.h"

namespace aonbharr::serve {

namespace {

namespace asio = boost::asio;
namespace json = dannan::json;
using dannan::http::Exchange;
using dannan::http::Response;
using dannan::http::Status;
using dannan::http::Verb;
using Field = boost::beast::http::field;
using ExchangePtr = std::shared_ptr<Exchange>;

// Past every byte a key may hold (printable ASCII), so a directory's path and it is a place after
// everything beneath the directory.
inline constexpr char past_every_key = '\x7f';

Response json_answer(Status status, const json::value& body) {
  Response out;
  out.status = status;
  out.headers.set(Field::content_type, "application/json");
  out.headers.set(Field::cache_control, "no-store");
  out.body = boost::json::serialize(body);
  return out;
}

Response unavailable(std::string_view code, std::string_view message) {
  auto out = admin_error(Status::service_unavailable, code, message);
  out.headers.set(Field::retry_after, "1");
  return out;
}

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

// Where the namespace goes on from, given the place a page reached: past a directory's contents, or
// past a file.
std::string resumed_from(const std::string& place) { return place.ends_with('/') ? place + past_every_key : place; }

}  // namespace

bool Caller::holds(std::string_view scope) const { return std::find(scopes.begin(), scopes.end(), scope) != scopes.end(); }

json::object admin_document() {
  auto out = json::parse(admin_document_text).value().as_object();
  out.at("info").as_object()["version"] = aonbharr::version;
  return out;
}

Response admin_error(Status status, std::string_view code, std::string_view message) {
  return json_answer(status, json::object{{"error", json::object{{"code", code}, {"message", message}}}});
}

Response admin_core_error(Status status, const std::string& reason) {
  switch (status) {
    case Status::not_found:
    case Status::method_not_allowed:
      return admin_error(status, "not_found", reason);
    case Status::service_unavailable:
      return unavailable("busy", reason);
    case Status::internal_server_error:
      return admin_error(status, "unavailable", reason);
    default:
      return admin_error(status, "invalid", reason);
  }
}

// A request's completion holds the core, so each exchange is answered whatever becomes of the API.
// The namespace is called with the lock held, so that it is not called once stop() has returned; the
// call waits on nothing.
struct AdminApi::Core : std::enable_shared_from_this<Core> {
  Core(names::Namespace& namespace_, CurrentTenants current, const AdminCheck& checking, AdminOptions given, asio::any_io_executor on,
       dannan::status::ScopedLogger logger)
      : names(namespace_), tenants(std::move(current)), check(checking), options(given), executor(std::move(on)), log(std::move(logger)) {}

  names::Namespace& names;
  const CurrentTenants tenants;
  const AdminCheck& check;
  const AdminOptions options;
  const asio::any_io_executor executor;
  const dannan::status::ScopedLogger log;

  dannan::contract::Mutex mutex;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;

  // One page of a listing being read.
  struct Walk {
    ExchangePtr exchange;
    std::string tenant;
    ListingQuery query;
    json::array items;
    std::optional<std::string> from;  // where the namespace goes on from
    std::size_t visits = 0;
  };

  template <class Call>
  bool unless_stopped(Call&& call) {
    dannan::contract::Lock lock(mutex);
    if (stopped) return false;
    call();
    return true;
  }

  // The caller, when it holds `scope`; otherwise the exchange is answered and nothing is given.
  bool permitted(Exchange& exchange, std::string_view scope) const {
    const auto caller = check.check(exchange.head());
    if (!caller) {
      auto out = admin_error(Status::unauthorized, "unauthorized", "a credential that resolves is needed");
      out.headers.set(Field::www_authenticate, "Bearer realm=\"aonbharr\"");
      exchange.respond(std::move(out));
      return false;
    }
    if (!caller->holds(scope)) {
      exchange.respond(admin_error(Status::forbidden, "forbidden", "the credential does not hold " + std::string(scope)));
      return false;
    }
    return true;
  }

  void document(const ExchangePtr& exchange) const {
    if (permitted(*exchange, read_scope)) exchange->respond(json_answer(Status::ok, admin_document()));
  }

  void list(const ExchangePtr& exchange) {
    if (!permitted(*exchange, read_scope)) return;
    std::shared_ptr<const names::Tenants> all;
    if (!unless_stopped([&] { all = tenants(); })) return exchange->respond(unavailable("busy", "the server is stopping"));
    if (!all) return exchange->respond(unavailable("busy", "the server is starting"));
    auto walk = std::make_shared<Walk>();
    walk->exchange = exchange;
    walk->tenant = exchange->parameters().at("tenant");
    if (!all->records.contains(walk->tenant)) return exchange->respond(admin_error(Status::not_found, "not_found", "no such tenant"));
    try {
      walk->query = read_listing_query(exchange->query(), options.bounds);
    } catch (const BadQuery& why) {
      return exchange->respond(admin_error(Status::bad_request, "invalid", why.what()));
    }
    if (walk->query.after) walk->from = resumed_from(*walk->query.after);
    step(walk);
  }

  void step(const std::shared_ptr<Walk>& walk) {
    const bool asking = unless_stopped([&] {
      names.list(walk->tenant, walk->query.under, {walk->from}, executor, [self = shared_from_this(), walk](names::Listing got) { self->listed(walk, got); });
    });
    if (!asking) walk->exchange->respond(unavailable("busy", "the server is stopping"));
  }

  void listed(const std::shared_ptr<Walk>& walk, const names::Listing& got) {
    const bool whole = got.page.complete();
    // A page that stopped before its first key has no place to go on from.
    if (!got.finished || (!whole && !got.page.next.after)) {
      log.warn(walk->tenant + ": its paths were not listed: " + (got.why.empty() ? "the deadline passed" : got.why));
      return walk->exchange->respond(unavailable("unavailable", "the paths cannot be listed now"));
    }
    const auto& under = walk->query.under;
    // A page of nothing live is still a visit, so that a run of removed paths is bounded too.
    if (got.page.items.empty()) ++walk->visits;
    for (const auto& item : got.page.items) {
      ++walk->visits;
      if (item.path.size() <= under.size() || !item.path.starts_with(under)) continue;
      const auto rest = std::string_view(item.path).substr(under.size());
      const auto slash = rest.find('/');
      std::string place;
      if (slash != std::string_view::npos) {
        place = under + std::string(rest.substr(0, slash + 1));
        if (keeps(walk->query, json::object{{"path", place}})) walk->items.emplace_back(json::object{{"path", place}});
      } else {
        place = item.path;
        auto described_item = described(item);
        if (keeps(walk->query, described_item)) walk->items.emplace_back(std::move(described_item));
      }
      if (walk->items.size() >= walk->query.limit || walk->visits >= options.listing_visits) return finish(walk, place);
      if (slash != std::string_view::npos) {
        // The rest of this page is beneath the directory: go on past it.
        walk->from = resumed_from(place);
        return step(walk);
      }
    }
    if (whole) return finish(walk, std::nullopt);
    walk->from = *got.page.next.after;
    if (walk->visits >= options.listing_visits) return finish(walk, *got.page.next.after);
    step(walk);
  }

  void finish(const std::shared_ptr<Walk>& walk, const std::optional<std::string>& place) const {
    json::object out{{"items", std::move(walk->items)}};
    out["next"] = place ? json::value(listing_cursor(walk->query, *place)) : json::value(nullptr);
    walk->exchange->respond(json_answer(Status::ok, out));
  }
};

AdminApi::AdminApi(names::Namespace& names, CurrentTenants tenants, const AdminCheck& check, AdminOptions options, asio::any_io_executor executor,
                   dannan::status::ScopedLogger log)
    : _core(std::make_shared<Core>(names, std::move(tenants), check, options, std::move(executor), std::move(log))) {}

AdminApi::~AdminApi() { stop(); }

void AdminApi::add_routes(dannan::http::Router& router) {
  for (const auto verb : {Verb::get, Verb::head}) {
    router.add(verb, "/api/v1/tenants/{tenant}/paths", [core = _core](ExchangePtr exchange) { core->list(exchange); });
    router.add(verb, "/api/v1/openapi.json", [core = _core](ExchangePtr exchange) { core->document(exchange); });
  }
  // The contract has no 405: a method a route does not take is no such route.
  router.fallback([](ExchangePtr exchange, bool, std::vector<Verb>) { exchange->respond(admin_error(Status::not_found, "not_found", "no such route")); });
}

void AdminApi::stop() {
  dannan::contract::Lock lock(_core->mutex);
  _core->stopped = true;
}

}  // namespace aonbharr::serve
