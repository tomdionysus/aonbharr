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

#include "aonbharr/serve/cache_control.h"
#include "aonbharr/serve/request.h"
#include "dannan/contract/thread_safety.h"

namespace aonbharr::serve {

namespace {

namespace asio = boost::asio;
using dannan::http::Exchange;
using dannan::http::Headers;
using dannan::http::Status;
using dannan::http::Verb;
using Field = boost::beast::http::field;
using ExchangePtr = std::shared_ptr<Exchange>;

// What a request asked, read from its head while the exchange is in flight.
struct Asked {
  Target target;
  bool head_only = false;
};

}  // namespace

// A request's completions hold the core, so each exchange is answered whatever becomes of the
// files. The store and the namespace are called with the lock held, so that none is called once
// stop() has returned; neither call waits on anything.
struct Files::Core : std::enable_shared_from_this<Core> {
  Core(ObjectReads& reads, names::Namespace& namespace_, CurrentTenants current, asio::any_io_executor on, dannan::status::ScopedLogger logger,
       FilesOptions given)
      : objects(reads), names(namespace_), tenants(std::move(current)), executor(std::move(on)), log(std::move(logger)), options(given) {
    if (options.piece_bytes == 0 || options.line_bytes == 0) throw std::invalid_argument("serve: piece_bytes and line_bytes must each be at least 1");
    if (options.read_deadline <= std::chrono::milliseconds::zero()) throw std::invalid_argument("serve: read_deadline must be positive");
  }

  ObjectReads& objects;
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
    std::shared_ptr<const names::Tenants> loaded;
    if (!unless_stopped([&] { loaded = tenants(); })) return try_again(*exchange, "the server is stopping");
    auto target = read_target(exchange, std::move(loaded), options.line_bytes);
    if (!target) return;

    const Asked asked{std::move(*target), exchange->head().method() == Verb::head};
    const bool asking = unless_stopped([&] {
      names.lookup(asked.target.tenant, asked.target.path, executor,
                   [self = shared_from_this(), asked](names::Lookup found) { self->looked_up(asked, found); });
    });
    if (!asking) asked.target.reply.try_again("the server is stopping");
  }

  void looked_up(const Asked& asked, const names::Lookup& found) {
    const auto& reply = asked.target.reply;
    switch (found.outcome) {
      case names::LookupOutcome::found:
        return serve(asked, found.key, *found.entry);
      case names::LookupOutcome::redirect: {
        // The path has no empty segment, so this never reads as another authority.
        auto out = plain(Status::moved_permanently, "the directory is at its path with a slash");
        out.headers.set(Field::location, asked.target.path + "/" + asked.target.query);
        return reply.respond(std::move(out));
      }
      case names::LookupOutcome::absent:
        return reply.refuse(Status::not_found, "nothing is here");
      case names::LookupOutcome::refused:
        log.error(found.key + ": its register is not an entry: " + found.why);
        return reply.refuse(Status::internal_server_error, "what is stored here cannot be served");
      case names::LookupOutcome::unavailable:
        log.warn(asked.target.path + ": the lookup was not answered: " + found.why);
        return reply.try_again("the path cannot be looked up now");
    }
  }

  void serve(const Asked& asked, const std::string& key, const names::Entry& entry) {
    const auto& reply = asked.target.reply;
    if (entry.access != names::Access::everyone) {
      auto out = plain(Status::unauthorized, "this needs a token");
      out.headers.set(Field::www_authenticate, R"(Bearer realm="aonbharr")");
      return reply.respond(std::move(out));
    }
    Headers fields;
    fields.set(Field::content_type, entry.media_type);
    fields.set(Field::etag, entity_tag(entry));
    if (const auto cache = cache_control(entry.cache.inherit ? asked.target.record->cache : entry.cache); !cache.empty())
      fields.set(Field::cache_control, cache);
    const auto length = entry.content.length;
    if (asked.head_only || length == 0) return begin(reply, std::move(fields), length, nullptr);

    // The namespace answers no entry whose id is not of Dagda's width.
    dagda::store::ObjectId id{};
    std::copy(entry.content.id.begin(), entry.content.id.end(), id.bytes.begin());
    const bool reading = unless_stopped([&] {
      objects.read(id, options.read_deadline, executor, [self = shared_from_this(), reply, key, length, fields = std::move(fields)](ObjectRead read) mutable {
        self->was_read(reply, key, length, std::move(fields), std::move(read));
      });
    });
    if (!reading) reply.try_again("the server is stopping");
  }

  void was_read(const Reply& reply, const std::string& key, uint64_t length, Headers fields, ObjectRead read) {
    switch (read.answer) {
      case ReadAnswer::read:
        break;
      case ReadAnswer::named_and_gone:
        // Not 404: the path has a file, and asking again cannot give it.
        log.error(key + ": its object is gone, held by no member: " + read.why);
        return reply.refuse(Status::internal_server_error, "what is stored here cannot be served");
      case ReadAnswer::copies_unreachable:
      case ReadAnswer::unavailable:
        // Held by nothing in reach is not gone: a node that is away may hold it.
        log.warn(key + ": its object was not read: " + read.why);
        return reply.try_again("the file cannot be read now");
    }
    if (read.object->bytes.size() != length) {
      log.error(key + ": its object is " + std::to_string(read.object->bytes.size()) + " bytes and its entry says " + std::to_string(length));
      return reply.refuse(Status::internal_server_error, "what is stored here cannot be served");
    }
    begin(reply, std::move(fields), length, std::move(read.object));
  }

  // The head, then `object`'s bytes; none for a HEAD or an empty entry.
  void begin(const Reply& reply, Headers fields, uint64_t length, dagda::store::ObjectData object) {
    reply.begin(Status::ok, std::move(fields), length,
                [self = shared_from_this(), exchange = reply.exchange().shared_from_this(), object = std::move(object)](bool ok) {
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

Files::Files(ObjectReads& objects, names::Namespace& names, CurrentTenants tenants, asio::any_io_executor executor, dannan::status::ScopedLogger log,
             FilesOptions options)
    : _core(std::make_shared<Core>(objects, names, std::move(tenants), std::move(executor), std::move(log), options)) {}

Files::~Files() { stop(); }

void Files::add_routes(dannan::http::Router& router) {
  for (const auto verb : {Verb::get, Verb::head}) router.add(verb, "/{path...}", [core = _core](ExchangePtr exchange) { core->answer(exchange); });
}

void Files::stop() {
  dannan::contract::Lock lock(_core->mutex);
  _core->stopped = true;
}

}  // namespace aonbharr::serve
