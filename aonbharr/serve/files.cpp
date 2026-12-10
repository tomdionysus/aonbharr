//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/files.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "aonbharr/names/path.h"
#include "dannan/contract/thread_safety.h"
#include "dannan/encoding/base.h"

namespace aonbharr::serve {

namespace {

namespace asio = boost::asio;
using dannan::http::Exchange;
using dannan::http::Headers;
using dannan::http::Response;
using dannan::http::Status;
using dannan::http::Verb;
using Field = boost::beast::http::field;
using ExchangePtr = std::shared_ptr<Exchange>;

// An answer with no file in it: its reason as plain text.
Response plain(Status status, std::string_view reason) {
  Response out;
  out.status = status;
  out.headers.set(Field::content_type, "text/plain; charset=utf-8");
  out.body = std::string(reason) + "\n";
  return out;
}

void refuse(Exchange& exchange, Status status, std::string_view reason) { exchange.respond(plain(status, reason)); }

void try_again(Exchange& exchange, std::string_view reason) {
  auto out = plain(Status::service_unavailable, reason);
  out.headers.set(Field::retry_after, "1");
  exchange.respond(std::move(out));
}

// The Cache-Control a policy asks for; empty: no field.
std::string cache_control(const names::CachePolicy& policy) {
  std::string out;
  const auto add = [&out](const std::string& directive) { out += (out.empty() ? "" : ", ") + directive; };
  if (policy.no_store) add("no-store");
  if (policy.no_cache) add("no-cache");
  if (policy.immutable) add("immutable");
  if (policy.max_age) add("max-age=" + std::to_string(*policy.max_age));
  return out;
}

// What a request asked, read from its head while the exchange is in flight.
struct Asked {
  ExchangePtr exchange;
  bool head_only = false;
  std::string path;            // in normal form
  std::string query;           // as sent, its `?` included; empty when there was none
  names::CachePolicy inherit;  // the tenant's policy
};

}  // namespace

// A request's completions hold the core, so each exchange is answered whatever becomes of the
// files. The store and the namespace are called with the lock held, so that none is called once
// stop() has returned; neither call waits on anything.
struct Files::Core : std::enable_shared_from_this<Core> {
  Core(dagda::Context& context, names::Namespace& namespace_, CurrentTenants current, asio::any_io_executor on, dannan::status::ScopedLogger logger,
       FilesOptions given)
      : store(context), names(namespace_), tenants(std::move(current)), executor(std::move(on)), log(std::move(logger)), options(given) {
    if (options.piece_bytes == 0) throw std::invalid_argument("serve: piece_bytes must be at least 1");
    if (options.read_deadline <= std::chrono::milliseconds::zero()) throw std::invalid_argument("serve: read_deadline must be positive");
  }

  dagda::Context& store;
  names::Namespace& names;
  const CurrentTenants tenants;
  const asio::any_io_executor executor;
  const dannan::status::ScopedLogger log;
  const FilesOptions options;

  dannan::contract::Mutex mutex;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;

  // Runs `call` unless stopped; says whether it ran.
  template <class Call>
  bool unless_stopped(Call&& call) {
    dannan::contract::Lock lock(mutex);
    if (stopped) return false;
    call();
    return true;
  }

  void answer(const ExchangePtr& exchange) {
    const auto& head = exchange->head();
    if (head.count(Field::host) != 1) return refuse(*exchange, Status::bad_request, "a request names its Host exactly once");
    const std::string_view host(head[Field::host].data(), head[Field::host].size());
    const std::string_view target(head.target().data(), head.target().size());

    Asked asked;
    asked.exchange = exchange;
    asked.head_only = head.method() == Verb::head;
    const auto question = target.find('?');
    if (question != std::string_view::npos) asked.query = target.substr(question);
    try {
      asked.path = names::normalise_path(target.substr(0, question));
    } catch (const names::BadPath& why) {
      return refuse(*exchange, Status::bad_request, why.what());
    }

    std::shared_ptr<const names::Tenants> loaded;
    if (!unless_stopped([&] { loaded = tenants(); })) return try_again(*exchange, "the server is stopping");
    if (!loaded) return try_again(*exchange, "the server is starting");
    const auto tenant = loaded->hosts.select(host);
    if (!tenant) return refuse(*exchange, Status::misdirected_request, "this host is not served here");
    asked.inherit = loaded->records.at(*tenant).cache;

    const auto path = asked.path;
    const bool asking = unless_stopped([&] {
      names.lookup(*tenant, path, executor, [self = shared_from_this(), asked = std::move(asked)](names::Lookup found) { self->looked_up(asked, found); });
    });
    if (!asking) try_again(*exchange, "the server is stopping");
  }

  void looked_up(const Asked& asked, const names::Lookup& found) {
    switch (found.outcome) {
      case names::LookupOutcome::found:
        return serve(asked, found.key, *found.entry);
      case names::LookupOutcome::redirect: {
        // The path has no empty segment, so this never reads as another authority.
        auto out = plain(Status::moved_permanently, "the directory is at its path with a slash");
        out.headers.set(Field::location, asked.path + "/" + asked.query);
        return asked.exchange->respond(std::move(out));
      }
      case names::LookupOutcome::absent:
        return refuse(*asked.exchange, Status::not_found, "nothing is here");
      case names::LookupOutcome::refused:
        log.error(found.key + ": its register is not an entry: " + found.why);
        return refuse(*asked.exchange, Status::internal_server_error, "what is stored here cannot be served");
      case names::LookupOutcome::unavailable:
        log.warn(asked.path + ": the lookup was not answered: " + found.why);
        return try_again(*asked.exchange, "the path cannot be looked up now");
    }
  }

  void serve(const Asked& asked, const std::string& key, const names::Entry& entry) {
    if (entry.access != names::Access::everyone) {
      auto out = plain(Status::unauthorized, "this needs a token");
      out.headers.set(Field::www_authenticate, "Bearer");
      return asked.exchange->respond(std::move(out));
    }
    Headers fields;
    fields.set(Field::content_type, entry.media_type);
    fields.set(Field::etag, "\"" + dannan::encoding::hex(entry.content.id) + "\"");
    if (const auto cache = cache_control(entry.cache.inherit ? asked.inherit : entry.cache); !cache.empty()) fields.set(Field::cache_control, cache);
    const auto length = entry.content.length;
    if (asked.head_only || length == 0) return begin(asked.exchange, std::move(fields), length, nullptr);

    // The namespace answers no entry whose id is not of Dagda's width.
    dagda::store::ObjectId id{};
    std::copy(entry.content.id.begin(), entry.content.id.end(), id.bytes.begin());
    const auto exchange = asked.exchange;
    const bool reading = unless_stopped([&] {
      store.objects().read(id, {}, options.read_deadline, executor,
                           [self = shared_from_this(), exchange, key, length, fields = std::move(fields)](dagda::store::ReadResult read) mutable {
                             self->was_read(exchange, key, length, std::move(fields), std::move(read));
                           });
    });
    if (!reading) try_again(*exchange, "the server is stopping");
  }

  void was_read(const ExchangePtr& exchange, const std::string& key, uint64_t length, Headers fields, dagda::store::ReadResult read) {
    using dagda::store::ReadEnd;
    if (read.end != ReadEnd::served || !read.object) {
      // Held by nothing present is not gone: a node that is away may hold it.
      log.warn(key + ": its object was not read: " +
               (read.end == ReadEnd::not_found   ? "no node present holds it"
                : read.end == ReadEnd::timed_out ? "the deadline passed"
                                                 : "the store could not answer"));
      return try_again(*exchange, "the file cannot be read now");
    }
    if (read.object->bytes.size() != length) {
      log.error(key + ": its object is " + std::to_string(read.object->bytes.size()) + " bytes and its entry says " + std::to_string(length));
      return refuse(*exchange, Status::internal_server_error, "what is stored here cannot be served");
    }
    begin(exchange, std::move(fields), length, std::move(read.object));
  }

  // The head, then `object`'s bytes; none for a HEAD or an empty entry.
  void begin(const ExchangePtr& exchange, Headers fields, uint64_t length, dagda::store::ObjectData object) {
    exchange->begin(Status::ok, std::move(fields), length, [self = shared_from_this(), exchange, object = std::move(object)](bool ok) {
      if (ok) self->send(exchange, object, 0);
    });
  }

  // The bytes from `from`, the next piece once the client has taken this one. A client that has
  // gone ends it: the connection is closed already.
  void send(const ExchangePtr& exchange, const dagda::store::ObjectData& object, std::size_t from) {
    if (!object || from == object->bytes.size()) return exchange->end();
    const auto size = std::min(options.piece_bytes, object->bytes.size() - from);
    std::string piece(reinterpret_cast<const char*>(object->bytes.data()) + from, size);
    exchange->write(std::move(piece), [self = shared_from_this(), exchange, object, next = from + size](bool ok) {
      if (ok) self->send(exchange, object, next);
    });
  }
};

Files::Files(dagda::Context& store, names::Namespace& names, CurrentTenants tenants, asio::any_io_executor executor, dannan::status::ScopedLogger log,
             FilesOptions options)
    : _core(std::make_shared<Core>(store, names, std::move(tenants), std::move(executor), std::move(log), options)) {}

Files::~Files() { stop(); }

void Files::add_routes(dannan::http::Router& router) {
  for (const auto verb : {Verb::get, Verb::head}) router.add(verb, "/{path...}", [core = _core](ExchangePtr exchange) { core->answer(exchange); });
}

void Files::stop() {
  dannan::contract::Lock lock(_core->mutex);
  _core->stopped = true;
}

}  // namespace aonbharr::serve
