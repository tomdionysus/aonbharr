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
#include "aonbharr/serve/cache_control.h"
#include "aonbharr/serve/request.h"
#include "aonbharr/serve/tenant_json.h"
#include "aonbharr/version.h"
#include "dannan/contract/thread_safety.h"
#include "dannan/encoding/base.h"

namespace aonbharr::serve {

namespace {

namespace asio = boost::asio;
namespace json = dannan::json;
using dannan::admin::Call;
using dannan::admin::Code;
using dannan::http::Headers;
using dannan::http::Status;
using dannan::http::Verb;
using Field = boost::beast::http::field;
using CallPtr = std::shared_ptr<Call>;

// Past every byte a key may hold (printable ASCII), so a directory's path and it is a place after
// everything beneath the directory.
inline constexpr char past_every_key = '\x7f';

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

// What openapi.json says of a route, for the document the kit serves. That one's `components` holds
// schemas alone, so a parameter referred to is written out; the kit adds the path's captures and the
// `default` answer itself, so neither is given.
dannan::admin::RouteOptions route_options(const json::object& document, std::string_view path, std::string_view method, const ListingBounds& bounds) {
  const auto& route = document.at("paths").at(path).at(method).as_object();
  dannan::admin::RouteOptions out;
  out.summary = std::string(route.at("summary").as_string());
  if (const auto* parameters = route.if_contains("parameters")) {
    for (const auto& given : parameters->as_array()) {
      auto parameter = given.as_object();
      if (const auto* reference = parameter.if_contains("$ref")) {
        const std::string whole(reference->as_string());
        parameter = document.at("components").at("parameters").at(whole.substr(whole.rfind('/') + 1)).as_object();
      }
      if (parameter.at("name").as_string() == "limit") {
        // As this member is configured, not by default. One past the most is cut, so no maximum is stated.
        auto& schema = parameter.at("schema").as_object();
        schema.erase("maximum");
        schema["default"] = static_cast<uint64_t>(bounds.limit_default);
        parameter["description"] = "A limit above " + std::to_string(bounds.limit_max) + " is cut to it";
      }
      out.parameters.push_back(std::move(parameter));
    }
  }
  if (const auto* body = route.if_contains("requestBody")) out.request_body = body->as_object();
  for (const auto& [status, response] : route.at("responses").as_object())
    if (status != "default") out.responses[status] = response;
  return out;
}

}  // namespace

json::object admin_document() {
  auto out = json::parse(admin_document_text).value().as_object();
  out.at("info").as_object()["version"] = aonbharr::version;
  return out;
}

json::object admin_schemas() { return admin_document().at("components").at("schemas").as_object(); }

// A request's completion holds the core, so each call is answered whatever becomes of the API.
// The namespace is called with the lock held, so that it is not called once stop() has returned; the
// call waits on nothing.
struct AdminApi::Core : std::enable_shared_from_this<Core> {
  Core(names::Namespace& namespace_, CurrentTenants current, NotLoaded why, RequestWrite writing, AdminOptions given, dannan::status::ScopedLogger logger)
      : names(namespace_), tenants(std::move(current)), not_loaded(std::move(why)), write(std::move(writing)), options(given), log(std::move(logger)) {}

  names::Namespace& names;
  const CurrentTenants tenants;
  const NotLoaded not_loaded;
  const RequestWrite write;
  const AdminOptions options;
  const dannan::status::ScopedLogger log;
  const ListShape paths = path_list();
  const ListShape tenant_shape = tenant_list();

  dannan::contract::Mutex mutex;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;

  // One page of a listing being read.
  struct Walk {
    CallPtr call;
    std::string tenant;
    ListingQuery query;
    json::array items;
    std::optional<std::string> from;  // where the namespace goes on from
    std::size_t visits = 0;
  };

  template <class Then>
  bool unless_stopped(Then&& then) {
    dannan::contract::Lock lock(mutex);
    if (stopped) return false;
    then();
    return true;
  }

  // The tenants in force, or none when the call has been answered.
  std::shared_ptr<const names::Tenants> in_force(Call& call) {
    std::shared_ptr<const names::Tenants> all;
    std::string why;
    if (!unless_stopped([&] {
          all = tenants();
          if (!all) why = not_loaded();
        })) {
      refuse_for_now(call, Code::busy(), "the server is stopping");
      return nullptr;
    }
    if (!all) refuse_for_now(call, Code::busy(), why);
    return all;
  }

  // The tenants are held whole, so they are sorted and filtered whole, then paged.
  void list_tenants(const CallPtr& call) {
    const auto all = in_force(*call);
    if (!all) return;
    ListingQuery query;
    try {
      query = read_list_query(call->exchange()->query(), tenant_shape, options.bounds);
    } catch (const BadQuery& why) {
      call->refuse(Code::invalid(), why.what());
      return;
    }
    std::vector<json::object> items;
    for (const auto& [id, tenant] : all->records) items.push_back(tenant_json(id, tenant));
    call->respond(Status::ok, whole_page(query, tenant_shape, std::move(items)));
  }

  void one_tenant(const CallPtr& call) {
    const auto all = in_force(*call);
    if (!all) return;
    const auto found = all->records.find(call->exchange()->parameters().at("tenant"));
    if (found == all->records.end()) {
      call->refuse(Code::not_found(), "no such tenant");
      return;
    }
    call->respond(Status::ok, tenant_json(found->first, found->second), tagged(tenant_tag(found->second)));
  }

  // A tenant write (POST, or PUT with If-Match): its body read whole and parsed, then asked of the
  // intake, whose answer is posted here.
  void write_tenant(const CallPtr& call, bool add) {
    std::string id;
    std::function<bool(const dannan::net::Bytes&)> matches;
    if (!add) {
      id = call->exchange()->parameters().at("tenant");
      if (!names::is_tenant_id(id)) {
        call->refuse(Code::not_found(), "no such tenant");
        return;
      }
      std::vector<std::string_view> lines;
      const auto [first, last] = call->exchange()->head().equal_range(Field::if_match);
      for (auto line = first; line != last; ++line) lines.push_back(line->value());
      if (lines.empty()) {
        call->refuse(Code::if_match_required(), "a change needs If-Match, from GET");
        return;
      }
      std::optional<std::vector<std::string>> tags;
      try {
        tags = if_match_tags(lines);
      } catch (const BadBody& why) {
        call->refuse(Code::invalid(), why.what());
        return;
      }
      // Compared strongly, so a weak tag never matches; `*` matches whatever record there is.
      matches = [tags = std::move(tags)](const dannan::net::Bytes& record) {
        if (!tags) return true;
        try {
          return std::find(tags->begin(), tags->end(), tenant_tag(names::decode_tenant(record))) != tags->end();
        } catch (const names::BadTenant&) {
          return false;
        }
      };
    }
    call->read_json(tenant_body_fields(add ? "id" : ""),
                    [core = shared_from_this(), call, add, id = std::move(id), matches = std::move(matches)](std::optional<json::object> body) mutable {
                      if (body) core->ask(call, add, std::move(id), std::move(matches), *body);
                    });
  }

  void ask(const CallPtr& call, bool add, std::string id, std::function<bool(const dannan::net::Bytes&)> matches, const json::object& body) {
    names::TenantWrite asked;
    try {
      if (add) {
        id = text_of(body, "id");
        if (!names::is_tenant_id(id)) throw BadBody("id is lower-case letters, digits and hyphens, at most 63, not starting or ending with a hyphen");
      }
      asked.record = tenant_of(body, options.body_bytes);
      (void)names::encode(asked.record);
    } catch (const BadBody& why) {
      call->refuse(Code::invalid(), why.what());
      return;
    } catch (const names::BadTenant& why) {
      call->refuse(Code::invalid(), why.what());
      return;
    }
    asked.kind = add ? names::TenantWrite::Kind::add : names::TenantWrite::Kind::change;
    asked.tenant = id;
    asked.matches = std::move(matches);
    auto done = [call, add, id](names::TenantWritten written) { answer(*call, add, id, written); };
    if (!unless_stopped([&] { write(std::move(asked), call->executor(), std::move(done)); })) refuse_for_now(*call, Code::busy(), "the server is stopping");
  }

  static void answer(Call& call, bool add, const std::string& id, const names::TenantWritten& written) {
    using Outcome = names::TenantWritten::Outcome;
    switch (written.outcome) {
      case Outcome::made: {
        names::Tenant tenant;
        try {
          tenant = names::decode_tenant(written.record);
        } catch (const names::BadTenant&) {
          // The intake has written it; what it holds is learned with GET.
          call.refuse(Code::internal(), "the write was made and its record cannot be read here");
          return;
        }
        call.respond(add ? Status::created : Status::ok, tenant_json(id, tenant), tagged(tenant_tag(tenant)));
        return;
      }
      case Outcome::duplicate:
        call.refuse(Code::duplicate(), "the id is held, by a tenant or a retired one");
        return;
      case Outcome::absent:
        call.refuse(Code::not_found(), "no such tenant");
        return;
      case Outcome::changed:
        call.refuse(Code::changed(), "the tenant is no longer the version If-Match names");
        return;
      case Outcome::refused:
        call.refuse(Code::invalid(), "no record can carry it");
        return;
      case Outcome::busy:
        return refuse_for_now(call, Code::busy(), "another write for the tenant waits");
      case Outcome::unavailable:
        return refuse_for_now(call, Code::unavailable(), "not every member answered and agreed; nothing was written");
      case Outcome::unknown:
        break;
    }
    refuse_for_now(call, Code::timed_out(), "the write is not confirmed; whether it was made is learned with GET");
  }

  void list(const CallPtr& call) {
    const auto all = in_force(*call);
    if (!all) return;
    auto walk = std::make_shared<Walk>();
    walk->call = call;
    walk->tenant = call->exchange()->parameters().at("tenant");
    if (!all->records.contains(walk->tenant)) {
      call->refuse(Code::not_found(), "no such tenant");
      return;
    }
    try {
      walk->query = read_list_query(call->exchange()->query(), paths, options.bounds);
    } catch (const BadQuery& why) {
      call->refuse(Code::invalid(), why.what());
      return;
    }
    if (walk->query.after) walk->from = resumed_from(*walk->query.after);
    step(walk);
  }

  void step(const std::shared_ptr<Walk>& walk) {
    const bool asking = unless_stopped([&] {
      names.list(walk->tenant, walk->query.under, {walk->from}, walk->call->executor(),
                 [self = shared_from_this(), walk](names::Listing got) { self->listed(walk, got); });
    });
    if (!asking) refuse_for_now(*walk->call, Code::busy(), "the server is stopping");
  }

  void listed(const std::shared_ptr<Walk>& walk, const names::Listing& got) {
    const bool whole = got.page.complete();
    // A page that stopped before its first key has no place to go on from.
    if (!got.finished || (!whole && !got.page.next.after)) {
      log.warn(walk->tenant + ": its paths were not listed: " + (got.why.empty() ? "the deadline passed" : got.why));
      return refuse_for_now(*walk->call, Code::unavailable(), "the paths cannot be listed now");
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
    walk->call->respond(Status::ok, out);
  }
};

AdminApi::AdminApi(names::Namespace& names, CurrentTenants tenants, NotLoaded not_loaded, RequestWrite write, AdminOptions options,
                   dannan::status::ScopedLogger log)
    : _core(std::make_shared<Core>(names, std::move(tenants), std::move(not_loaded), std::move(write), options, std::move(log))) {}

AdminApi::~AdminApi() { stop(); }

void AdminApi::add_routes(dannan::admin::Api& api) {
  const std::string read(read_scope), admin(admin_scope);
  const auto document = admin_document();
  // HEAD wherever GET is (RFC 9110 9.1).
  const auto reading = [&](std::string_view path) {
    auto out = route_options(document, path, "get", _core->options.bounds);
    out.head = true;
    return out;
  };
  const auto writing = [&](std::string_view path, std::string_view method) {
    auto out = route_options(document, path, method, _core->options.bounds);
    out.deadline = _core->options.write_wait;
    out.body_bytes = _core->options.body_bytes;
    return out;
  };
  api.add(Verb::get, "/api/v1/tenants", read, [core = _core](CallPtr call) { core->list_tenants(call); }, reading("/tenants"));
  api.add(Verb::get, "/api/v1/tenants/{tenant}", read, [core = _core](CallPtr call) { core->one_tenant(call); }, reading("/tenants/{tenant}"));
  api.add(Verb::get, "/api/v1/tenants/{tenant}/paths", read, [core = _core](CallPtr call) { core->list(call); }, reading("/tenants/{tenant}/paths"));
  api.add(Verb::post, "/api/v1/tenants", admin, [core = _core](CallPtr call) { core->write_tenant(call, true); }, writing("/tenants", "post"));
  api.add(Verb::put, "/api/v1/tenants/{tenant}", admin, [core = _core](CallPtr call) { core->write_tenant(call, false); }, writing("/tenants/{tenant}", "put"));
}

void AdminApi::stop() {
  dannan::contract::Lock lock(_core->mutex);
  _core->stopped = true;
}

}  // namespace aonbharr::serve
