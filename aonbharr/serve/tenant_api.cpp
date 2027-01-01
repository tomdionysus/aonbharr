//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/tenant_api.h"

#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant_claims.h"
#include "aonbharr/serve/admin_api.h"
#include "aonbharr/serve/spread.h"
#include "aonbharr/serve/tenant_json.h"
#include "dannan/contract/thread_safety.h"
#include "dannan/identity/crypto.h"

namespace aonbharr::serve {

namespace {

namespace json = dannan::json;
using dannan::admin::Call;
using dannan::admin::Code;
using dannan::http::Headers;
using dannan::http::Status;
using dannan::http::Verb;
using names::ClaimState;
using names::identity_text;
using names::NamedTenant;
using names::TenantIdentity;
using names::TenantSaved;
using Field = boost::beast::http::field;
using CallPtr = std::shared_ptr<Call>;
using States = std::map<std::string, ClaimState>;

// One that is not known is waiting, as after a write whose claims could not be asked for.
std::string stands(const States& states, const std::string& key) {
  const auto found = states.find(key);
  return std::string(names::claim_state_name(found == states.end() ? ClaimState::waiting : found->second));
}

json::object described(const TenantIdentity& identity, const NamedTenant& tenant, const States& states) {
  auto out = tenant_json(identity_text(identity), tenant.record);
  out["name"] = tenant.name;
  json::object hosts;
  for (const auto& host : tenant.record.hosts) hosts[host] = stands(states, names::host_key(host));
  out["claims"] = json::object{{"name", stands(states, names::name_key(tenant.name))}, {"hosts", std::move(hosts)}};
  return out;
}

// Over the name, then the record's encoding, whose first byte no name can hold. The claims are not in it: they
// are not the tenant's to change.
std::string tag_of(const NamedTenant& tenant) {
  dannan::identity::Sha256Hasher hasher;
  hasher.update(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(tenant.name.data()), tenant.name.size()));
  const auto record = names::encode(tenant.record);
  hasher.update(std::span<const uint8_t>(record));
  return "\"" + dannan::identity::hex(hasher.finish()) + "\"";
}

// Why a tenant cannot be shown, none when it can. Never the entries' keys: an upload key's has its verifier.
std::optional<std::string> hidden(const names::TenantsHeld& here, const TenantIdentity& identity) {
  if (here.arriving.contains(identity)) return "it is still arriving here";
  const auto found = here.unreadable.find(identity);
  if (found == here.unreadable.end()) return std::nullopt;
  const auto count = found->second.size();
  return std::to_string(count) + " of its entries cannot be read";
}

json::object hidden_json(const TenantIdentity& identity, const std::string& why) { return {{"id", identity_text(identity)}, {"unreadable", why}}; }

std::string joined(const std::vector<std::string>& items, std::string_view between) {
  std::string out;
  for (const auto& item : items) out += (out.empty() ? "" : std::string(between)) + item;
  return out;
}

NamedTenant wanted_of(const json::object& body, std::size_t body_bytes) {
  NamedTenant out{text_of(body, "name"), tenant_of(body, body_bytes)};
  if (!names::is_tenant_id(out.name)) throw BadBody("name is lower-case letters, digits and hyphens, at most 63, not starting or ending with a hyphen");
  (void)names::encode(out.record);
  return out;
}

}  // namespace

// A request's completion holds the core, so each call is answered whatever becomes of the API. The writes and
// the claiming are called with the lock held, so that neither is called once stop() has returned.
struct TenantApi::Core : std::enable_shared_from_this<Core> {
  Core(names::TenantWrites& tenant_writes, names::TenantClaiming& tenant_claiming, DrawIdentity drawing, TenantApiOptions given,
       dannan::status::ScopedLogger logger)
      : writes(tenant_writes), claiming(tenant_claiming), draw(std::move(drawing)), options(given), log(std::move(logger)) {}

  names::TenantWrites& writes;
  names::TenantClaiming& claiming;
  const DrawIdentity draw;
  const TenantApiOptions options;
  const dannan::status::ScopedLogger log;
  const ListShape shape = named_tenant_list();

  dannan::contract::Mutex mutex;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;

  template <class Then>
  void unless_stopped(Call& call, Then&& then) {
    {
      dannan::contract::Lock lock(mutex);
      if (!stopped) return then();
    }
    refuse_for_now(call, Code::busy(), "the server is stopping");
  }

  // The tenant the path names, or none when the call has been answered.
  static std::optional<TenantIdentity> named(Call& call) {
    const auto identity = names::identity_named(call.exchange()->parameters().at("tenant"));
    if (!identity) call.refuse(Code::not_found(), "no such tenant");
    return identity;
  }

  // Tells `then` what stands here, unless it could not be read, which is answered.
  template <class Then>
  void look(const CallPtr& call, std::optional<TenantIdentity> only, Then then) {
    unless_stopped(*call, [&] {
      claiming.look(only, call->executor(), [self = shared_from_this(), call, then = std::move(then)](const names::TenantsStanding& standing) {
        if (!standing.why.empty()) self->log.warn("the tenants were not read whole: " + joined(standing.why, "; "));
        if (!standing.answered) return refuse_for_now(*call, Code::busy(), "the tenants cannot be read now");
        then(standing);
      });
    });
  }

  void list(const CallPtr& call) {
    ListingQuery query;
    try {
      query = read_list_query(call->exchange()->query(), shape, options.bounds);
    } catch (const BadQuery& why) {
      call->refuse(Code::invalid(), why.what());
      return;
    }
    look(call, std::nullopt, [self = shared_from_this(), call, query = std::move(query)](const names::TenantsStanding& standing) {
      const auto& here = standing.here;
      std::vector<json::object> items;
      for (const auto& [identity, tenant] : here.tenants) items.push_back(described(identity, tenant, standing.states.at(identity)));
      for (const auto& identity : here.arriving) items.push_back(hidden_json(identity, *hidden(here, identity)));
      for (const auto& [identity, entries] : here.unreadable) items.push_back(hidden_json(identity, *hidden(here, identity)));
      call->respond(Status::ok, whole_page(query, self->shape, std::move(items)));
    });
  }

  void one(const CallPtr& call) {
    const auto identity = named(*call);
    if (!identity) return;
    look(call, identity, [call, identity = *identity](const names::TenantsStanding& standing) {
      if (const auto found = standing.here.tenants.find(identity); found != standing.here.tenants.end())
        call->respond(Status::ok, described(identity, found->second, standing.states.at(identity)), tagged(tag_of(found->second)));
      else if (const auto why = hidden(standing.here, identity))
        call->respond(Status::ok, hidden_json(identity, *why));
      else
        call->refuse(Code::not_found(), "no such tenant");
    });
  }

  void add(const CallPtr& call) {
    if (!unguarded_by_if_match(*call)) return;
    read_wanted(call, [self = shared_from_this(), call](NamedTenant wanted) {
      self->unless_stopped(*call, [&] {
        const auto identity = self->draw();
        self->writes.add(identity, std::move(wanted), call->executor(), self->told(call, identity, Status::created));
      });
    });
  }

  void change(const CallPtr& call) {
    const auto identity = named(*call);
    if (!identity || !unguarded_by_if_match(*call)) return;
    read_wanted(call, [self = shared_from_this(), call, identity = *identity](NamedTenant wanted) {
      self->unless_stopped(*call, [&] {
        // Its upload keys are not the body's to give, so they stay.
        auto to = [wanted = std::move(wanted)](const NamedTenant& held) {
          auto out = wanted;
          out.record.upload_keys = held.record.upload_keys;
          return std::optional(std::move(out));
        };
        self->writes.change(identity, std::move(to), call->executor(), self->told(call, identity, Status::ok));
      });
    });
  }

  void end(const CallPtr& call) {
    const auto identity = named(*call);
    if (!identity || !unguarded_by_if_match(*call)) return;
    unless_stopped(*call, [&] { writes.end(*identity, {}, call->executor(), told(call, *identity, Status::no_content)); });
  }

  // False when the call has been answered: If-Held is refused until Dannan can keep it. `*` asks only that there is such a tenant, as every change does.
  static bool unguarded_by_if_match(Call& call) {
    if (const auto& head = call.exchange()->head(); head.find("If-Held") != head.end()) {
      call.refuse(Code::own("aonbharr.if_held", Status::not_implemented), "If-Held is not kept yet, and a write is not made without what it asks");
      return false;
    }
    std::vector<std::string_view> lines;
    const auto [first, last] = call.exchange()->head().equal_range(Field::if_match);
    for (auto line = first; line != last; ++line) lines.push_back(line->value());
    if (lines.empty()) return true;
    try {
      if (!if_match_tags(lines)) return true;
    } catch (const BadBody& why) {
      call.refuse(Code::invalid(), why.what());
      return false;
    }
    call.refuse(Code::invalid(), "a tenant is a merged object: a change is guarded by If-Held, not If-Match");
    return false;
  }

  template <class Then>
  void read_wanted(const CallPtr& call, Then then) {
    call->read_json(tenant_body_fields("name"), [self = shared_from_this(), call, then = std::move(then)](std::optional<json::object> body) mutable {
      if (!body) return;
      std::optional<NamedTenant> wanted;
      try {
        wanted = wanted_of(*body, self->options.body_bytes);
      } catch (const BadBody& why) {
        call->refuse(Code::invalid(), why.what());
        return;
      } catch (const names::BadTenant& why) {
        call->refuse(Code::invalid(), why.what());
        return;
      }
      then(std::move(*wanted));
    });
  }

  // Answers with what became of a write: `whole` when it was made and held by as many as it is meant for.
  std::function<void(TenantSaved)> told(const CallPtr& call, const TenantIdentity& identity, Status whole) {
    return [self = shared_from_this(), call, identity, whole](const TenantSaved& saved) { self->answer(*call, identity, whole, saved); };
  }

  void answer(Call& call, const TenantIdentity& identity, Status whole, const TenantSaved& saved) const {
    using Outcome = TenantSaved::Outcome;
    if (saved.outcome != Outcome::made && !saved.why.empty()) log.warn(identity_text(identity) + ": " + saved.why);
    switch (saved.outcome) {
      case Outcome::made:
        return made(call, identity, whole, saved);
      case Outcome::duplicate:
        call.refuse(Code::duplicate(), "a tenant has that name");
        return;
      case Outcome::absent:
        call.refuse(Code::not_found(), "no such tenant");
        return;
      case Outcome::not_held:
        call.refuse(Code::own("aonbharr.not_held", Status::precondition_failed), "this node holds something other than was read");
        return;
      case Outcome::refused:
        call.refuse(Code::invalid(), "no record can carry it, or an entry of the tenant cannot be read here");
        return;
      case Outcome::busy:
        return refuse_for_now(call, Code::busy(), "another write of the tenant is in hand");
      case Outcome::unavailable:
        return refuse_for_now(call, Code::busy(), "the tenant cannot be read here now; nothing was written");
      case Outcome::unknown:
        break;
    }
    refuse_for_now(call, Code::timed_out(), "the write is not known to be made; whether it was is learned with GET");
  }

  void made(Call& call, const TenantIdentity& identity, Status whole, const TenantSaved& saved) const {
    const Spread spread{saved.held, saved.sought};
    const auto id = identity_text(identity);
    if (spread.is_short())
      log.warn(id + ": the write is held by " + std::to_string(spread.held) + " of " + std::to_string(spread.sought) +
               " nodes; not known to hold it: " + (saved.unseen.empty() ? "not said" : joined(saved.unseen, ", ")));
    if (!saved.claims.why.empty()) log.warn(id + ": its claims are to be asked for again: " + joined(saved.claims.why, "; "));
    Headers headers;
    json::object body;
    if (whole == Status::no_content) {
      if (!spread.is_short()) {
        call.respond_empty(Status::no_content);
        return;
      }
      whole = Status::ok;
    } else if (!saved.tenant) {
      call.refuse(Code::internal(), "the write was made and the tenant cannot be read here");
      return;
    } else {
      headers = tagged(tag_of(*saved.tenant));
      body = described(identity, *saved.tenant, saved.claims.states);
    }
    tell_spread(spread, headers, body);
    call.respond(whole, body, std::move(headers));
  }
};

TenantApi::TenantApi(names::TenantWrites& writes, names::TenantClaiming& claiming, DrawIdentity draw, TenantApiOptions options,
                     dannan::status::ScopedLogger log)
    : _core(std::make_shared<Core>(writes, claiming, std::move(draw), options, std::move(log))) {}

TenantApi::~TenantApi() { stop(); }

void TenantApi::add_routes(dannan::admin::Api& api) {
  const std::string read(read_scope), admin(admin_scope), all = "/api/v1/tenants", each = all + "/{tenant}";
  // HEAD wherever GET is (RFC 9110 9.1).
  const auto reading = [](std::string summary) {
    dannan::admin::RouteOptions out;
    out.summary = std::move(summary);
    out.head = true;
    return out;
  };
  const auto writing = [&](std::string summary) {
    dannan::admin::RouteOptions out;
    out.summary = std::move(summary);
    out.deadline = _core->options.write_wait;
    out.body_bytes = _core->options.body_bytes;
    return out;
  };
  api.add(Verb::get, all, read, [core = _core](CallPtr call) { core->list(call); }, reading("The tenants this node holds"));
  api.add(Verb::get, each, read, [core = _core](CallPtr call) { core->one(call); }, reading("One tenant, and where its claims stand"));
  api.add(Verb::post, all, admin, [core = _core](CallPtr call) { core->add(call); }, writing("Add a tenant"));
  api.add(Verb::put, each, admin, [core = _core](CallPtr call) { core->change(call); }, writing("Change a tenant's name and settings, whole"));
  api.add(Verb::delete_, each, admin, [core = _core](CallPtr call) { core->end(call); }, writing("End a tenant for good"));
}

void TenantApi::stop() {
  dannan::contract::Lock lock(_core->mutex);
  _core->stopped = true;
}

}  // namespace aonbharr::serve
