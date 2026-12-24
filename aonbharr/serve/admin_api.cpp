//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/admin_api.h"

#include <algorithm>
#include <set>
#include <utility>

#include "aonbharr/admin_document.h"
#include "aonbharr/serve/cache_control.h"
#include "aonbharr/serve/request.h"
#include "aonbharr/version.h"
#include "dannan/contract/thread_safety.h"
#include "dannan/encoding/base.h"
#include "dannan/identity/crypto.h"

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

// A tenant as the admin API answers it (openapi.json, Tenant): an upload key's id and scope, never
// its verifier.
json::object described(const std::string& id, const names::Tenant& tenant) {
  json::array hosts, fallback_except, upload_keys;
  for (const auto& host : tenant.hosts) hosts.emplace_back(host);
  for (const auto& prefix : tenant.fallback_except) fallback_except.emplace_back(prefix);
  for (const auto& key : tenant.upload_keys) upload_keys.emplace_back(json::object{{"id", key.id}, {"scope", key.scope}});
  json::object headers;
  for (const auto& header : tenant.headers) headers[header.name] = header.value;
  return {
      {"id", id},
      {"hosts", std::move(hosts)},
      {"durability", tenant.durability == names::Durability::replicated ? "replicated" : "durable"},
      {"entries_max", tenant.entries_max},
      {"upload_max", tenant.upload_max},
      {"cache", cache_control(tenant.cache)},
      {"index", tenant.index},
      {"fallback", tenant.fallback},
      {"fallback_except", std::move(fallback_except)},
      {"headers", std::move(headers)},
      {"upload_keys", std::move(upload_keys)},
  };
}

// The tenant's version, strong (RFC 9110 8.8.3): the digest of its record, which changes with
// anything the tenant answers with.
std::string tag_of(const names::Tenant& tenant) {
  dannan::identity::Sha256Hasher hasher;
  const auto bytes = names::encode(tenant);
  hasher.update(std::span<const uint8_t>(bytes));
  return "\"" + dannan::identity::hex(hasher.finish()) + "\"";
}

// A body that is not the contract's NewTenant or TenantSettings.
struct BadBody : std::runtime_error {
  using std::runtime_error::runtime_error;
};

const json::value& member(const json::object& body, std::string_view name) {
  const auto found = body.find(name);
  if (found == body.end()) throw BadBody(std::string(name) + " is required");
  return found->value();
}

std::string text_of(const json::object& body, std::string_view name) {
  const auto& value = member(body, name);
  if (!value.is_string()) throw BadBody(std::string(name) + " is a string");
  return std::string(value.as_string());
}

uint64_t count_of(const json::object& body, std::string_view name) {
  const auto& value = member(body, name);
  if (value.is_uint64()) return value.as_uint64();
  if (value.is_int64() && value.as_int64() >= 0) return static_cast<uint64_t>(value.as_int64());
  throw BadBody(std::string(name) + " is a whole number from 0");
}

// Ascending, as a record holds it; a repeat is refused, not merged, as the caller meant two.
std::vector<std::string> texts_of(const json::object& body, std::string_view name) {
  const auto& value = member(body, name);
  if (!value.is_array()) throw BadBody(std::string(name) + " is an array of strings");
  std::set<std::string> out;
  for (const auto& item : value.as_array()) {
    if (!item.is_string()) throw BadBody(std::string(name) + " is an array of strings");
    if (!out.emplace(item.as_string()).second) throw BadBody(std::string(name) + " repeats an item");
  }
  return {out.begin(), out.end()};
}

// The tenant a body asks for, every field the contract names and no other (`id` among them for a
// NewTenant), and its id when it has one. Its keys are not given here.
names::Tenant tenant_of(const json::object& body, bool with_id, std::size_t cache_bytes) {
  const std::size_t fields = with_id ? 10 : 9;
  if (body.size() != fields)
    throw BadBody(with_id ? "a NewTenant has id and the nine settings, and nothing else" : "TenantSettings are the nine settings, and nothing else");
  names::Tenant out;
  out.hosts = texts_of(body, "hosts");
  const auto durability = text_of(body, "durability");
  if (durability == "replicated") {
    out.durability = names::Durability::replicated;
  } else if (durability == "durable") {
    out.durability = names::Durability::durable;
  } else {
    throw BadBody("durability is replicated or durable");
  }
  out.entries_max = count_of(body, "entries_max");
  out.upload_max = count_of(body, "upload_max");
  const auto cache = text_of(body, "cache");
  const auto asked = read_cache_control({cache}, cache_bytes);
  if (!asked.refused.empty()) throw BadBody("cache: " + asked.refused);
  out.cache = asked.policy.value_or(names::CachePolicy{});
  out.index = text_of(body, "index");
  out.fallback = text_of(body, "fallback");
  out.fallback_except = texts_of(body, "fallback_except");
  const auto& headers = member(body, "headers");
  if (!headers.is_object()) throw BadBody("headers is an object of strings");
  for (const auto& header : headers.as_object()) {
    if (!header.value().is_string()) throw BadBody("headers is an object of strings");
    out.headers.push_back({std::string(header.key()), std::string(header.value().as_string())});
  }
  std::sort(out.headers.begin(), out.headers.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
  return out;
}

// The tags an If-Match field lists (RFC 9110 13.1.1), or nothing for `*`; a weak one is kept with its
// prefix, so it never equals a strong tag. Throws BadBody when the field is no list of tags.
std::optional<std::vector<std::string>> tags_of(const std::vector<std::string_view>& lines) {
  std::vector<std::string> out;
  for (auto rest : lines) {
    while (!rest.empty()) {
      const auto start = rest.find_first_not_of(" \t,");
      if (start == std::string_view::npos) break;
      rest.remove_prefix(start);
      if (rest.front() == '*') {
        if (lines.size() != 1 || rest.find_first_not_of(" \t", 1) != std::string_view::npos || !out.empty())
          throw BadBody("If-Match is * alone, or a list of tags");
        return std::nullopt;
      }
      const std::size_t open = rest.starts_with("W/") ? 2 : 0;
      if (rest.size() <= open || rest[open] != '"') throw BadBody("If-Match is a list of tags (RFC 9110 8.8.3)");
      const auto close = rest.find('"', open + 1);
      if (close == std::string_view::npos) throw BadBody("If-Match is a list of tags (RFC 9110 8.8.3)");
      out.emplace_back(rest.substr(0, close + 1));
      rest.remove_prefix(close + 1);
      const auto next = rest.find_first_not_of(" \t");
      if (next != std::string_view::npos && rest[next] != ',') throw BadBody("If-Match is a list of tags (RFC 9110 8.8.3)");
    }
  }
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
  Core(names::Namespace& namespace_, CurrentTenants current, RequestWrite writing, const AdminCheck& checking, AdminOptions given, asio::any_io_executor on,
       dannan::status::ScopedLogger logger)
      : names(namespace_),
        tenants(std::move(current)),
        write(std::move(writing)),
        check(checking),
        options(given),
        executor(std::move(on)),
        log(std::move(logger)) {}

  names::Namespace& names;
  const CurrentTenants tenants;
  const RequestWrite write;
  const AdminCheck& check;
  const AdminOptions options;
  const asio::any_io_executor executor;
  const dannan::status::ScopedLogger log;
  const ListShape paths = path_list();
  const ListShape tenant_shape = tenant_list();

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

  // The tenants in force, or none when the exchange has been answered.
  std::shared_ptr<const names::Tenants> in_force(Exchange& exchange) {
    std::shared_ptr<const names::Tenants> all;
    if (!unless_stopped([&] { all = tenants(); })) {
      exchange.respond(unavailable("busy", "the server is stopping"));
      return nullptr;
    }
    if (!all) exchange.respond(unavailable("busy", "the server is starting"));
    return all;
  }

  // The tenants are held whole, so they are sorted and filtered whole, then paged.
  void list_tenants(const ExchangePtr& exchange) {
    if (!permitted(*exchange, read_scope)) return;
    const auto all = in_force(*exchange);
    if (!all) return;
    ListingQuery query;
    try {
      query = read_list_query(exchange->query(), tenant_shape, options.bounds);
    } catch (const BadQuery& why) {
      return exchange->respond(admin_error(Status::bad_request, "invalid", why.what()));
    }
    std::vector<json::object> kept;
    for (const auto& [id, tenant] : all->records) {
      auto item = described(id, tenant);
      if (keeps(query, tenant_shape, item) && past_cursor(query, tenant_shape, item)) kept.push_back(std::move(item));
    }
    const auto before = [&](const json::object& a, const json::object& b) { return comes_before(query, tenant_shape, a, b); };
    const bool more = kept.size() > query.limit;
    const auto shown = more ? query.limit : kept.size();
    std::partial_sort(kept.begin(), kept.begin() + static_cast<std::ptrdiff_t>(shown), kept.end(), before);
    kept.resize(shown);
    json::object out;
    out["next"] = more ? json::value(list_cursor(query, tenant_shape, kept.back())) : json::value(nullptr);
    json::array items;
    for (auto& item : kept) items.emplace_back(std::move(item));
    out["items"] = std::move(items);
    exchange->respond(json_answer(Status::ok, out));
  }

  void one_tenant(const ExchangePtr& exchange) {
    if (!permitted(*exchange, read_scope)) return;
    const auto all = in_force(*exchange);
    if (!all) return;
    const auto found = all->records.find(exchange->parameters().at("tenant"));
    if (found == all->records.end()) return exchange->respond(admin_error(Status::not_found, "not_found", "no such tenant"));
    auto out = json_answer(Status::ok, described(found->first, found->second));
    out.headers.set(Field::etag, tag_of(found->second));
    exchange->respond(std::move(out));
  }

  // A tenant write (POST, or PUT with If-Match): its body read whole and parsed, then asked of the
  // intake, whose answer is posted here.
  void write_tenant(const ExchangePtr& exchange, bool add) {
    if (!permitted(*exchange, admin_scope)) return;
    std::string id;
    std::function<bool(const dannan::net::Bytes&)> matches;
    if (!add) {
      id = exchange->parameters().at("tenant");
      if (!names::is_tenant_id(id)) return exchange->respond(admin_error(Status::not_found, "not_found", "no such tenant"));
      std::vector<std::string_view> lines;
      const auto [first, last] = exchange->head().equal_range(Field::if_match);
      for (auto line = first; line != last; ++line) lines.push_back(line->value());
      if (lines.empty()) return exchange->respond(admin_error(Status::precondition_required, "if_match_required", "a change needs If-Match, from GET"));
      std::optional<std::vector<std::string>> tags;
      try {
        tags = tags_of(lines);
      } catch (const BadBody& why) {
        return exchange->respond(admin_error(Status::bad_request, "invalid", why.what()));
      }
      // Compared strongly, so a weak tag never matches; `*` matches whatever record there is.
      matches = [tags = std::move(tags)](const dannan::net::Bytes& record) {
        if (!tags) return true;
        try {
          return std::find(tags->begin(), tags->end(), tag_of(names::decode_tenant(record))) != tags->end();
        } catch (const names::BadTenant&) {
          return false;
        }
      };
    }
    exchange->read_whole(options.body_bytes, [core = shared_from_this(), exchange, add, id = std::move(id), matches = std::move(matches)](
                                                 std::optional<std::string> body, std::string why) mutable {
      // Past the bound the core has answered 413, and this answer is not given.
      if (!body) return exchange->respond(admin_error(Status::bad_request, "invalid", "the body was not read: " + why));
      core->ask(exchange, add, std::move(id), std::move(matches), *body);
    });
  }

  void ask(const ExchangePtr& exchange, bool add, std::string id, std::function<bool(const dannan::net::Bytes&)> matches, const std::string& body) {
    names::TenantWrite asked;
    try {
      std::string why;
      const auto parsed = json::parse(body, &why);
      if (!parsed || !parsed->is_object()) throw BadBody(parsed ? "the body is a JSON object" : "the body is not JSON: " + why);
      const auto& whole = parsed->as_object();
      if (add) {
        id = text_of(whole, "id");
        if (!names::is_tenant_id(id)) throw BadBody("id is lower-case letters, digits and hyphens, at most 63, not starting or ending with a hyphen");
      }
      asked.record = tenant_of(whole, add, options.body_bytes);
      (void)names::encode(asked.record);
    } catch (const BadBody& why) {
      return exchange->respond(admin_error(Status::bad_request, "invalid", why.what()));
    } catch (const names::BadTenant& why) {
      return exchange->respond(admin_error(Status::bad_request, "invalid", why.what()));
    }
    asked.kind = add ? names::TenantWrite::Kind::add : names::TenantWrite::Kind::change;
    asked.tenant = id;
    asked.matches = std::move(matches);
    auto done = [exchange, add, id](names::TenantWritten written) { answer(*exchange, add, id, written); };
    if (!unless_stopped([&] { write(std::move(asked), executor, std::move(done)); })) exchange->respond(unavailable("busy", "the server is stopping"));
  }

  static void answer(Exchange& exchange, bool add, const std::string& id, const names::TenantWritten& written) {
    using Outcome = names::TenantWritten::Outcome;
    switch (written.outcome) {
      case Outcome::made: {
        names::Tenant tenant;
        try {
          tenant = names::decode_tenant(written.record);
        } catch (const names::BadTenant&) {
          // The intake has written it; what it holds is learned with GET.
          return exchange.respond(admin_error(Status::internal_server_error, "internal", "the write was made and its record cannot be read here"));
        }
        auto out = json_answer(add ? Status::created : Status::ok, described(id, tenant));
        out.headers.set(Field::etag, tag_of(tenant));
        return exchange.respond(std::move(out));
      }
      case Outcome::duplicate:
        return exchange.respond(admin_error(Status::conflict, "duplicate", "the id is held, by a tenant or a retired one"));
      case Outcome::absent:
        return exchange.respond(admin_error(Status::not_found, "not_found", "no such tenant"));
      case Outcome::changed:
        return exchange.respond(admin_error(Status::precondition_failed, "changed", "the tenant is no longer the version If-Match names"));
      case Outcome::refused:
        return exchange.respond(admin_error(Status::bad_request, "invalid", "no record can carry it"));
      case Outcome::busy:
        return exchange.respond(unavailable("busy", "another write for the tenant waits"));
      case Outcome::unavailable:
        return exchange.respond(unavailable("unavailable", "not every member answered and agreed; nothing was written"));
      case Outcome::unknown:
        break;
    }
    exchange.respond(unavailable("timed_out", "the write is not confirmed; whether it was made is learned with GET"));
  }

  void list(const ExchangePtr& exchange) {
    if (!permitted(*exchange, read_scope)) return;
    const auto all = in_force(*exchange);
    if (!all) return;
    auto walk = std::make_shared<Walk>();
    walk->exchange = exchange;
    walk->tenant = exchange->parameters().at("tenant");
    if (!all->records.contains(walk->tenant)) return exchange->respond(admin_error(Status::not_found, "not_found", "no such tenant"));
    try {
      walk->query = read_list_query(exchange->query(), paths, options.bounds);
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
        if (keeps(walk->query, paths, json::object{{"path", place}})) walk->items.emplace_back(json::object{{"path", place}});
      } else {
        place = item.path;
        auto described_item = described(item);
        if (keeps(walk->query, paths, described_item)) walk->items.emplace_back(std::move(described_item));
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

AdminApi::AdminApi(names::Namespace& names, CurrentTenants tenants, RequestWrite write, const AdminCheck& check, AdminOptions options,
                   asio::any_io_executor executor, dannan::status::ScopedLogger log)
    : _core(std::make_shared<Core>(names, std::move(tenants), std::move(write), check, options, std::move(executor), std::move(log))) {}

AdminApi::~AdminApi() { stop(); }

void AdminApi::add_routes(dannan::http::Router& router) {
  for (const auto verb : {Verb::get, Verb::head}) {
    router.add(verb, "/api/v1/tenants", [core = _core](ExchangePtr exchange) { core->list_tenants(exchange); });
    router.add(verb, "/api/v1/tenants/{tenant}", [core = _core](ExchangePtr exchange) { core->one_tenant(exchange); });
    router.add(verb, "/api/v1/tenants/{tenant}/paths", [core = _core](ExchangePtr exchange) { core->list(exchange); });
    router.add(verb, "/api/v1/openapi.json", [core = _core](ExchangePtr exchange) { core->document(exchange); });
  }
  router.add(Verb::post, "/api/v1/tenants", [core = _core](ExchangePtr exchange) { core->write_tenant(exchange, true); });
  router.add(Verb::put, "/api/v1/tenants/{tenant}", [core = _core](ExchangePtr exchange) { core->write_tenant(exchange, false); });
  // The contract has no 405: a method a route does not take is no such route.
  router.fallback([](ExchangePtr exchange, bool, std::vector<Verb>) { exchange->respond(admin_error(Status::not_found, "not_found", "no such route")); });
}

void AdminApi::stop() {
  dannan::contract::Lock lock(_core->mutex);
  _core->stopped = true;
}

}  // namespace aonbharr::serve
