//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/administrators_api.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aonbharr/serve/admin_api.h"
#include "aonbharr/serve/spread.h"
#include "aonbharr/serve/tenant_json.h"
#include "dannan/contract/thread_safety.h"

namespace aonbharr::serve {

namespace {

namespace json = dannan::json;
using dannan::admin::Call;
using dannan::admin::Code;
using dannan::http::Headers;
using dannan::http::Status;
using dannan::http::Verb;
using dannan::net::Bytes;
using node::AdministratorEntries;
using Field = boost::beast::http::field;
using CallPtr = std::shared_ptr<Call>;

constexpr std::string_view digits = "0123456789abcdef";
constexpr std::size_t digest_bytes = 32;

std::string hex(std::span<const uint8_t> bytes) {
  std::string out;
  for (const auto byte : bytes) {
    out += digits[byte >> 4];
    out += digits[byte & 0x0f];
  }
  return out;
}

// Only the lower-case form, so that one record has one path.
std::optional<Bytes> unhex(std::string_view text, std::size_t bytes) {
  if (text.size() != bytes * 2) return std::nullopt;
  Bytes out;
  for (std::size_t i = 0; i < text.size(); i += 2) {
    const auto high = digits.find(text[i]), low = digits.find(text[i + 1]);
    if (high == std::string_view::npos || low == std::string_view::npos) return std::nullopt;
    out.push_back(static_cast<uint8_t>(high << 4 | low));
  }
  return out;
}

std::string joined(const std::vector<std::string>& items, std::string_view between) {
  std::string out;
  for (const auto& item : items) out += (out.empty() ? "" : std::string(between)) + item;
  return out;
}

// What a record's key holds here.
enum class Held : uint8_t { absent, readable, unreadable, withdrawn };

template <class Decode>
Held held_at(const AdministratorEntries& entries, const std::string& key, Decode decode) {
  if (entries.contains(node::withdrawn_key(key))) return Held::withdrawn;
  const auto found = entries.find(key);
  if (found == entries.end()) return Held::absent;
  try {
    decode(found->second);
    return Held::readable;
  } catch (const node::BadAdministrator&) {
    return Held::unreadable;
  }
}

bool grants_admin(const dannan::admin::Token& token) {
  for (const auto& scope : token.scopes)
    if (scope == admin_scope) return true;
  return false;
}

// What this node's view holds after a write, for the caller who may have taken the last away.
json::object remaining_of(const AdministratorEntries& entries) {
  const auto now = node::administrators_of(entries);
  bool tokens = false;
  for (const auto& token : now.tokens) tokens = tokens || grants_admin(token);
  return {{"admin_tokens", tokens}, {"issuers", !now.issuers.empty()}};
}

json::object token_json(const std::string& key, const dannan::admin::Token& token) {
  json::object out{{"key", key}, {"subject", token.subject}};
  if (token.name) out["name"] = *token.name;
  json::array scopes;
  for (const auto& scope : token.scopes) scopes.emplace_back(scope);
  out["scopes"] = std::move(scopes);
  return out;
}

json::object issuer_json(const std::string& id, const node::TrustedIssuer& issuer) { return {{"id", id}, {"url", issuer.url}, {"root", issuer.root_pem}}; }

// The readable issuers that stand here, by id.
std::map<std::string, node::TrustedIssuer> issuers_of(const AdministratorEntries& entries) {
  std::map<std::string, node::TrustedIssuer> out;
  for (auto at = entries.lower_bound(std::string(node::issuer_prefix)); at != entries.end() && at->first.starts_with(node::issuer_prefix); ++at) {
    if (entries.contains(node::withdrawn_key(at->first))) continue;
    try {
      out.emplace(at->first.substr(node::issuer_prefix.size()), node::decode_issuer(at->second));
    } catch (const node::BadAdministrator&) {
    }
  }
  return out;
}

// An issuer with the others of its URL, made apart on nodes cut off from one another.
json::object issuer_among(const std::string& id, const node::TrustedIssuer& issuer, const std::map<std::string, node::TrustedIssuer>& issuers) {
  auto out = issuer_json(id, issuer);
  json::array same;
  for (const auto& [other, theirs] : issuers)
    if (other != id && theirs.url == issuer.url) same.emplace_back(other);
  if (!same.empty()) out["same_url"] = std::move(same);
  return out;
}

ListShape shape_of(std::string key, std::vector<std::string> texts) {
  ListShape out;
  out.key = key;
  out.fields.push_back(ListField{key, ListField::Kind::text, {}});
  for (const auto& text : texts) out.fields.push_back(ListField{text, ListField::Kind::text, {}});
  out.text_fields = std::move(texts);
  return out;
}

dannan::admin::Token token_of(const json::object& body, Bytes digest) {
  dannan::admin::Token out;
  out.subject = text_of(body, "subject");
  out.digest = std::move(digest);
  if (body.contains("name")) out.name = text_of(body, "name");
  for (const auto& scope : body.at("scopes").as_array()) {
    if (!scope.is_string()) throw BadBody("scopes is a list of strings");
    const std::string named(scope.as_string());
    if (named != read_scope && named != admin_scope) throw BadBody("a scope is aonbharr:read or aonbharr:admin");
    for (const auto& had : out.scopes)
      if (had == named) throw BadBody("a scope is named once");
    out.scopes.push_back(named);
  }
  (void)node::encode(out);
  return out;
}

node::TrustedIssuer issuer_of(const json::object& body) {
  node::TrustedIssuer out{text_of(body, "url"), text_of(body, "root")};
  (void)node::encode(out);
  return out;
}

}  // namespace

// A request's completion holds the core, so each call is answered whatever becomes of the API. The space is
// called with the lock held, so that it is not called once stop() has returned.
struct AdministratorsApi::Core : std::enable_shared_from_this<Core> {
  Core(node::AdministratorsSpace& held, Lacking lack, DrawIssuer drawing, AdministratorsApiOptions given, dannan::status::ScopedLogger logger)
      : space(held), lacking(std::move(lack)), draw(std::move(drawing)), options(given), log(std::move(logger)) {}

  node::AdministratorsSpace& space;
  const Lacking lacking;
  const DrawIssuer draw;
  const AdministratorsApiOptions options;
  const dannan::status::ScopedLogger log;
  const ListShape tokens_shape = shape_of("key", {"subject", "name"});
  const ListShape issuers_shape = shape_of("id", {"url"});

  dannan::contract::Mutex mutex;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;

  // What a write found and what it is to say of it.
  struct Seen {
    AdministratorEntries entries;
    std::optional<std::string> lacking;
  };

  template <class Then>
  void unless_stopped(Call& call, Then&& then) {
    {
      dannan::contract::Lock lock(mutex);
      if (!stopped) return then();
    }
    refuse_for_now(call, Code::busy(), "the server is stopping");
  }

  // Tells `then` what this node holds, unless it cannot be read; a read is refused while the copy is not
  // whole, and a write is told why.
  template <class Then>
  void look(const CallPtr& call, bool reading, Then then) {
    auto lack = lacking();
    if (reading && lack) return refuse_for_now(*call, Code::busy(), "this node's copy of the administrators is not whole: " + *lack);
    unless_stopped(*call, [&] {
      space.read(options.deadline, call->executor(),
                 [self = shared_from_this(), call, lack = std::move(lack), then = std::move(then)](node::AdministratorsRead read) mutable {
                   if (!read.answered) {
                     self->log.warn("the administrators were not read: " + read.why);
                     return refuse_for_now(*call, Code::busy(), "the administrators cannot be read now");
                   }
                   then(Seen{std::move(read.entries), lack});
                 });
    });
  }

  // False when the call has been answered: a write of a merged record takes neither If-Held, until Dannan
  // can keep it, nor If-Match.
  static bool unguarded(Call& call) {
    const auto& head = call.exchange()->head();
    if (head.find("If-Held") != head.end()) {
      call.refuse(Code::own("aonbharr.if_held", Status::bad_request), "this version does not take If-Held yet; nothing was written");
      return false;
    }
    if (head.find(Field::if_match) != head.end()) {
      call.refuse(Code::own("aonbharr.merged", Status::precondition_failed),
                  "an administrator is a merged record: a write is guarded by If-Held, not If-Match");
      return false;
    }
    return true;
  }

  // The contract's table has no 410: the code tells a withdrawal from a record never made (404 not_found),
  // and a PUT, which could make a record, is refused by the record's own state, 409.
  static void withdrawn(Call& call) {
    call.refuse(Code::own("aonbharr.withdrawn", Status::not_found), "withdrawn: that is final, and the key or id is never used again");
  }
  static void withdrawn_not_written(Call& call) {
    call.refuse(Code::own("aonbharr.withdrawn", Status::conflict), "withdrawn: that is final, the key or id is never used again, and nothing was written");
  }

  // The token's digest the path names, or none when the call has been answered.
  static std::optional<Bytes> token_named(Call& call) {
    auto digest = unhex(call.exchange()->parameters().at("key"), digest_bytes);
    if (!digest) call.refuse(Code::invalid(), "the key is a token's SHA3-256 in lower-case hexadecimal");
    return digest;
  }

  static std::optional<std::string> issuer_named(Call& call) {
    const std::string id(call.exchange()->parameters().at("id"));
    if (!unhex(id, node::IssuerIdentity().size())) {
      call.refuse(Code::not_found(), "no such issuer");
      return std::nullopt;
    }
    return id;
  }

  std::string caller(const Call& call) const { return call.principal().subject; }

  // Writes `entries` and answers: `body` with how far it spread, whether this node's copy was whole, and,
  // when it may have taken the last administrator away, what is left.
  void write(const CallPtr& call, const std::string& what, Seen seen, AdministratorEntries entries, Status status, json::object body, bool taking,
             Headers headers = {}) {
    unless_stopped(*call, [&] {
      auto after = seen.entries;
      for (const auto& [key, value] : entries) after.insert_or_assign(key, value);
      space.write(std::move(entries), options.deadline, call->executor(),
                  [self = shared_from_this(), call, what, lack = std::move(seen.lacking), after = std::move(after), status, body = std::move(body), taking,
                   headers = std::move(headers)](node::AdministratorsWritten written) mutable {
                    if (!written.written) {
                      self->log.warn(what + ": the write is not known to be made: " + written.why);
                      return refuse_for_now(*call, Code::timed_out(), "the write is not known to be made; whether it was is learned with GET");
                    }
                    self->log.info(what + "; by " + self->caller(*call));
                    const Spread spread{written.held, written.sought};
                    if (spread.is_short())
                      self->log.warn(what + ": the write is held by " + std::to_string(spread.held) + " of " + std::to_string(spread.sought) +
                                     " nodes; not known to hold it: " + (written.unseen.empty() ? "not said" : joined(written.unseen, ", ")));
                    if (taking) body["remaining"] = remaining_of(after);
                    if (lack) body["whole"] = false;
                    tell_spread(spread, headers, body);
                    call->respond(lack && status == Status::created ? Status::ok : status, body, std::move(headers));
                  });
    });
  }

  // Of tokens.

  void list_tokens(const CallPtr& call) {
    ListingQuery query;
    try {
      query = read_list_query(call->exchange()->query(), tokens_shape, options.bounds);
    } catch (const BadQuery& why) {
      return (void)call->refuse(Code::invalid(), why.what());
    }
    look(call, true, [self = shared_from_this(), call, query = std::move(query)](Seen seen) {
      std::vector<json::object> items;
      const auto& entries = seen.entries;
      for (auto at = entries.lower_bound(std::string(node::token_prefix)); at != entries.end() && at->first.starts_with(node::token_prefix); ++at) {
        if (entries.contains(node::withdrawn_key(at->first))) continue;
        const auto key = at->first.substr(node::token_prefix.size());
        const auto digest = unhex(key, digest_bytes);
        if (!digest) continue;
        try {
          items.push_back(token_json(key, node::decode_token(*digest, at->second)));
        } catch (const node::BadAdministrator&) {
          items.push_back({{"key", key}, {"unreadable", true}});
        }
      }
      call->respond(Status::ok, whole_page(query, self->tokens_shape, std::move(items)));
    });
  }

  void one_token(const CallPtr& call) {
    auto digest = token_named(*call);
    if (!digest) return;
    look(call, true, [call, digest = std::move(*digest)](Seen seen) {
      const auto key = node::token_key(digest), id = hex(digest);
      switch (held_at(seen.entries, key, [&](const Bytes& bytes) { (void)node::decode_token(digest, bytes); })) {
        case Held::absent:
          return (void)call->refuse(Code::not_found(), "no such token");
        case Held::withdrawn:
          return withdrawn(*call);
        case Held::unreadable:
          return (void)call->respond(Status::ok, json::object{{"key", id}, {"unreadable", true}});
        case Held::readable:
          return (void)call->respond(Status::ok, token_json(id, node::decode_token(digest, seen.entries.at(key))));
      }
    });
  }

  void put_token(const CallPtr& call) {
    auto digest = token_named(*call);
    if (!digest || !unguarded(*call)) return;
    const std::vector<Call::Field> fields{{"subject", json::kind::string, true}, {"name", json::kind::string, false}, {"scopes", json::kind::array, true}};
    call->read_json(fields, [self = shared_from_this(), call, digest = std::move(*digest)](std::optional<json::object> body) mutable {
      if (!body) return;
      std::optional<dannan::admin::Token> wanted;
      try {
        wanted = token_of(*body, digest);
      } catch (const BadBody& why) {
        return (void)call->refuse(Code::invalid(), why.what());
      } catch (const node::BadAdministrator& why) {
        return (void)call->refuse(Code::invalid(), why.what());
      }
      self->look(call, false, [self, call, wanted = std::move(*wanted)](Seen seen) mutable {
        const auto key = node::token_key(wanted.digest), id = hex(wanted.digest);
        std::optional<dannan::admin::Token> was;
        switch (held_at(seen.entries, key, [&](const Bytes& bytes) { was = node::decode_token(wanted.digest, bytes); })) {
          case Held::withdrawn:
            return withdrawn_not_written(*call);
          case Held::unreadable:
            return (void)call->refuse(Code::invalid(), "the token's record cannot be read here: it can only be withdrawn");
          case Held::absent:
          case Held::readable:
            break;
        }
        const bool taking = was && grants_admin(*was) && !grants_admin(wanted);
        std::string scopes;
        for (const auto& scope : wanted.scopes) scopes += (scopes.empty() ? "" : ", ") + scope;
        const auto what = "token " + id + (was ? " changed" : " made") + ": subject " + wanted.subject + ", scopes " + (scopes.empty() ? "none" : scopes);
        self->write(call, what, std::move(seen), {{key, node::encode(wanted)}}, was ? Status::ok : Status::created, token_json(id, wanted), taking);
      });
    });
  }

  // Of either: a withdrawal, final, written once.

  void withdraw(const CallPtr& call, std::string key, std::string name, json::object body) {
    if (!unguarded(*call)) return;
    look(call, false, [self = shared_from_this(), call, key = std::move(key), name = std::move(name), body = std::move(body)](Seen seen) mutable {
      if (seen.entries.contains(node::withdrawn_key(key))) {
        body["remaining"] = remaining_of(seen.entries);
        if (seen.lacking) body["whole"] = false;
        return (void)call->respond(Status::ok, body);
      }
      self->write(call, name + " withdrawn", std::move(seen), {{node::withdrawn_key(key), node::encode_withdrawal()}}, Status::ok, std::move(body), true);
    });
  }

  void end_token(const CallPtr& call) {
    const auto digest = token_named(*call);
    if (!digest) return;
    const auto id = hex(*digest);
    withdraw(call, node::token_key(*digest), "token " + id, {{"key", id}, {"withdrawn", true}});
  }

  // Of issuers.

  void list_issuers(const CallPtr& call) {
    ListingQuery query;
    try {
      query = read_list_query(call->exchange()->query(), issuers_shape, options.bounds);
    } catch (const BadQuery& why) {
      return (void)call->refuse(Code::invalid(), why.what());
    }
    look(call, true, [self = shared_from_this(), call, query = std::move(query)](Seen seen) {
      const auto& entries = seen.entries;
      const auto issuers = issuers_of(entries);
      std::vector<json::object> items;
      for (auto at = entries.lower_bound(std::string(node::issuer_prefix)); at != entries.end() && at->first.starts_with(node::issuer_prefix); ++at) {
        if (entries.contains(node::withdrawn_key(at->first))) continue;
        const auto id = at->first.substr(node::issuer_prefix.size());
        if (!unhex(id, node::IssuerIdentity().size())) continue;
        const auto found = issuers.find(id);
        items.push_back(found == issuers.end() ? json::object{{"id", id}, {"unreadable", true}} : issuer_among(id, found->second, issuers));
      }
      call->respond(Status::ok, whole_page(query, self->issuers_shape, std::move(items)));
    });
  }

  void one_issuer(const CallPtr& call) {
    const auto id = issuer_named(*call);
    if (!id) return;
    look(call, true, [call, id = *id](Seen seen) {
      const auto key = std::string(node::issuer_prefix) + id;
      switch (held_at(seen.entries, key, [](const Bytes& bytes) { (void)node::decode_issuer(bytes); })) {
        case Held::absent:
          return (void)call->refuse(Code::not_found(), "no such issuer");
        case Held::withdrawn:
          return withdrawn(*call);
        case Held::unreadable:
          return (void)call->respond(Status::ok, json::object{{"id", id}, {"unreadable", true}});
        case Held::readable: {
          const auto issuers = issuers_of(seen.entries);
          return (void)call->respond(Status::ok, issuer_among(id, issuers.at(id), issuers));
        }
      }
    });
  }

  template <class Then>
  void read_issuer(const CallPtr& call, Then then) {
    const std::vector<Call::Field> fields{{"url", json::kind::string, true}, {"root", json::kind::string, true}};
    call->read_json(fields, [call, then = std::move(then)](std::optional<json::object> body) mutable {
      if (!body) return;
      std::optional<node::TrustedIssuer> wanted;
      try {
        wanted = issuer_of(*body);
      } catch (const BadBody& why) {
        return (void)call->refuse(Code::invalid(), why.what());
      } catch (const node::BadAdministrator& why) {
        return (void)call->refuse(Code::invalid(), why.what());
      }
      then(std::move(*wanted));
    });
  }

  void add_issuer(const CallPtr& call) {
    if (!unguarded(*call)) return;
    read_issuer(call, [self = shared_from_this(), call](node::TrustedIssuer wanted) {
      self->look(call, false, [self, call, wanted = std::move(wanted)](Seen seen) mutable {
        for (const auto& [id, issuer] : issuers_of(seen.entries))
          if (issuer.url == wanted.url) return (void)call->refuse(Code::duplicate(), "issuer " + id + " is trusted at that URL");
        const auto drawn = self->draw();
        const auto key = node::issuer_key(drawn);
        if (seen.entries.contains(key) || seen.entries.contains(node::withdrawn_key(key)))
          return (void)call->refuse(Code::internal(), "the identity drawn for the issuer is taken; nothing was written");
        const auto id = key.substr(node::issuer_prefix.size());
        Headers headers;
        headers.set(Field::location, issuers_route + "/" + id);
        const auto what = "issuer " + id + " made: " + wanted.url;
        auto body = issuer_json(id, wanted);
        self->write(call, what, std::move(seen), {{key, node::encode(wanted)}}, Status::created, std::move(body), false, std::move(headers));
      });
    });
  }

  void put_issuer(const CallPtr& call) {
    const auto id = issuer_named(*call);
    if (!id || !unguarded(*call)) return;
    read_issuer(call, [self = shared_from_this(), call, id = *id](node::TrustedIssuer wanted) {
      self->look(call, false, [self, call, id, wanted = std::move(wanted)](Seen seen) mutable {
        const auto key = std::string(node::issuer_prefix) + id;
        switch (held_at(seen.entries, key, [](const Bytes& bytes) { (void)node::decode_issuer(bytes); })) {
          case Held::absent:
            return (void)call->refuse(Code::not_found(), "no such issuer");
          case Held::withdrawn:
            return withdrawn_not_written(*call);
          case Held::unreadable:
            return (void)call->refuse(Code::invalid(), "the issuer's record cannot be read here: it can only be withdrawn");
          case Held::readable:
            break;
        }
        const auto what = "issuer " + id + " changed: " + wanted.url;
        auto body = issuer_json(id, wanted);
        self->write(call, what, std::move(seen), {{key, node::encode(wanted)}}, Status::ok, std::move(body), false);
      });
    });
  }

  void end_issuer(const CallPtr& call) {
    const auto id = issuer_named(*call);
    if (!id) return;
    withdraw(call, std::string(node::issuer_prefix) + *id, "issuer " + *id, {{"id", *id}, {"withdrawn", true}});
  }
};

AdministratorsApi::AdministratorsApi(node::AdministratorsSpace& space, Lacking lacking, DrawIssuer draw, AdministratorsApiOptions options,
                                     dannan::status::ScopedLogger log)
    : _core(std::make_shared<Core>(space, std::move(lacking), std::move(draw), options, std::move(log))) {}

AdministratorsApi::~AdministratorsApi() { stop(); }

void AdministratorsApi::add_routes(dannan::admin::Api& api) {
  const std::string admin(admin_scope), tokens = administrators_route, token = tokens + "/{key}", issuers = issuers_route, issuer = issuers + "/{id}";
  const auto document = admin_document();
  const auto& bounds = _core->options.bounds;
  // What admin/openapi.json says of each, as the tenants' routes have it. HEAD wherever GET is (RFC 9110 9.1).
  const auto reading = [&](std::string_view path) {
    auto out = route_options(document, path, "get", bounds);
    out.head = true;
    return out;
  };
  const auto writing = [&](std::string_view path, std::string_view method) {
    auto out = route_options(document, path, method, bounds);
    out.deadline = _core->options.deadline * 2;
    out.body_bytes = _core->options.body_bytes;
    return out;
  };
  const auto to = [core = _core](void (Core::*handle)(const CallPtr&)) { return [core, handle](CallPtr call) { (*core.*handle)(call); }; };
  api.add(Verb::get, tokens, admin, to(&Core::list_tokens), reading("/administrators"));
  api.add(Verb::get, token, admin, to(&Core::one_token), reading("/administrators/{key}"));
  api.add(Verb::put, token, admin, to(&Core::put_token), writing("/administrators/{key}", "put"));
  api.add(Verb::delete_, token, admin, to(&Core::end_token), writing("/administrators/{key}", "delete"));
  api.add(Verb::get, issuers, admin, to(&Core::list_issuers), reading("/issuers"));
  api.add(Verb::get, issuer, admin, to(&Core::one_issuer), reading("/issuers/{id}"));
  api.add(Verb::post, issuers, admin, to(&Core::add_issuer), writing("/issuers", "post"));
  api.add(Verb::put, issuer, admin, to(&Core::put_issuer), writing("/issuers/{id}", "put"));
  api.add(Verb::delete_, issuer, admin, to(&Core::end_issuer), writing("/issuers/{id}", "delete"));
}

void AdministratorsApi::stop() {
  dannan::contract::Lock lock(_core->mutex);
  _core->stopped = true;
}

}  // namespace aonbharr::serve
