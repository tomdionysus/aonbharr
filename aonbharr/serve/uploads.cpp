//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/uploads.h"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <deque>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aonbharr/serve/cache_control.h"
#include "aonbharr/serve/digest.h"
#include "aonbharr/serve/media_type.h"
#include "aonbharr/serve/request.h"
#include "aonbharr/serve/upload_key.h"
#include "dannan/contract/thread_safety.h"
#include "dannan/json/json.h"

namespace aonbharr::serve {

namespace {

namespace asio = boost::asio;
namespace json = dannan::json;
using dannan::contract::TimePoint;
using dannan::http::Exchange;
using dannan::http::Status;
using dannan::http::Verb;
using Field = boost::beast::http::field;
using ExchangePtr = std::shared_ptr<Exchange>;

constexpr std::string_view stopping = "the server is stopping";
constexpr std::string_view not_stored = "the upload cannot be stored now";

// How many members hold a file, of those that are to: its set, in reach or not.
struct Spread {
  std::size_t held = 0;
  std::size_t sought = 0;
  bool is_short() const { return held < sought; }
};

Spread spread_of(const dagda::store::WriteEvidence& written) {
  const auto in_set = std::count_if(written.replicas.begin(), written.replicas.end(), [](const auto& copy) { return copy.in_set; });
  return {written.acknowledged(), static_cast<std::size_t>(in_set)};
}

// The stack's web standard, "Changes": a write short of its spread has succeeded, and says so in a header and
// in the body. One that reached it says nothing of it.
void answer(const Reply& reply, Status status, json::object body, const std::string& etag = {}, const Spread& spread = {}) {
  dannan::http::Response out;
  out.status = status;
  out.headers.set(Field::content_type, "application/json");
  if (!etag.empty()) out.headers.set(Field::etag, etag);
  if (spread.is_short()) {
    out.headers.set("Tir-Spread", "held=" + std::to_string(spread.held) + ", sought=" + std::to_string(spread.sought));
    body["spread"] = json::object{{"held", spread.held}, {"sought", spread.sought}};
  }
  out.body = boost::json::serialize(body);
  reply.respond(std::move(out));
}

// What a client is told of a file that fewer hold than its tenant asks for. It names no node.
std::string not_confirmed(const Spread& spread, dagda::Durability level) {
  return "not confirmed: members that hold the file: " + std::to_string(spread.held) + "; its set: " + std::to_string(spread.sought) + "; asked for: `" +
         dagda::store::durability_name(level) + "`; send it again";
}

// For the log: each member and what became of its copy.
std::string copies_of(const dagda::store::WriteEvidence& written) {
  std::string out;
  for (const auto& copy : written.replicas) out += "; " + to_string(copy.node) + " " + dagda::store::replica_state_name(copy.state) + " " + copy.why;
  return out;
}

dagda::Durability level_of(names::Durability asked) {
  switch (asked) {
    case names::Durability::persisted:
      return dagda::Durability::persisted;
    case names::Durability::replicated:
      return dagda::Durability::replicated;
    case names::Durability::durable:
      return dagda::Durability::durable;
  }
  throw std::logic_error("an unknown durability");  // the record's reader refuses it
}

// RFC 9112 7: the coding's name in any case, with the list's whitespace around it.
bool is_chunked(std::string_view value) {
  while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.remove_prefix(1);
  while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) value.remove_suffix(1);
  constexpr std::string_view name = "chunked";
  return value.size() == name.size() && std::equal(value.begin(), value.end(), name.begin(), [](char a, char b) { return (a | 0x20) == b; });
}

struct Upload {
  explicit Upload(Reply to) : reply(std::move(to)) {}

  const Reply reply;
  std::string tenant;
  std::string path;
  std::string principal;  // the spool's: the tenant and the key
  names::Entry entry;
  std::optional<dannan::identity::Hash256> asked;  // the digest the client sent
  dagda::Durability level = dagda::Durability::replicated;
  uint64_t length = 0;  // sent in chunks, the most it may be until it is whole
  bool chunked = false;
  uint64_t received = 0;
  std::unique_ptr<Spool::Body> body;
  dannan::identity::Hash256 sha256;
  TimePoint until;  // no write or commit begins past it
  std::size_t tries = 0;
  std::optional<names::PathBase> base;  // what the path held when a commit first did not finish
  dagda::store::WriteEvidence written;
};
using UploadPtr = std::shared_ptr<Upload>;

}  // namespace

// An upload goes from one completion to the next, each holding the core, so every exchange is
// answered whatever becomes of the uploads. The store, the namespace and the spool are called with
// the lock held, so that none is called once stop() has returned; no call waits on anything.
struct Uploads::Core : std::enable_shared_from_this<Core> {
  Core(dagda::Context& context, names::Namespace& namespace_, Spool& spooled, CurrentTenants current, asio::any_io_executor on,
       const dannan::contract::TimeSource& clock, const dannan::contract::WallClock& date, NewUploadId drawn, dannan::status::ScopedLogger logger,
       UploadsOptions given)
      : store(context),
        names(namespace_),
        spool(spooled),
        tenants(std::move(current)),
        executor(std::move(on)),
        time(clock),
        wall(date),
        new_id(std::move(drawn)),
        log(std::move(logger)),
        options(given) {
    if (options.extent_bytes == 0 || options.piece_bytes == 0 || options.writing_max == 0 || options.tries_max == 0 || options.line_bytes == 0)
      throw std::invalid_argument("uploads: extent_bytes, piece_bytes, writing_max, tries_max and line_bytes must each be at least 1");
    if (options.write_deadline <= std::chrono::milliseconds::zero()) throw std::invalid_argument("uploads: write_deadline must be positive");
    if (options.idle <= options.write_deadline) throw std::invalid_argument("uploads: idle must be past write_deadline");
  }

  dagda::Context& store;
  names::Namespace& names;
  Spool& spool;
  const CurrentTenants tenants;
  const asio::any_io_executor executor;
  const dannan::contract::TimeSource& time;
  const dannan::contract::WallClock& wall;
  const NewUploadId new_id;
  const dannan::status::ScopedLogger log;
  const UploadsOptions options;
  const std::shared_ptr<std::atomic_bool> cancelled = std::make_shared<std::atomic_bool>(false);  // every write's

  dannan::contract::Mutex mutex;
  bool stopped DANNAN_GUARDED_BY(mutex) = false;
  std::size_t writing DANNAN_GUARDED_BY(mutex) = 0;
  // Whole on disk and waiting for a place. In order, so each in front began its deadline earlier and
  // has ended by this one's, its last commit aside: nothing here need watch the time.
  std::deque<UploadPtr> waiting DANNAN_GUARDED_BY(mutex);
  // Waiting for the client's next piece. Whoever takes an upload out, the read's end or stop(), goes
  // on with it; the other leaves it alone.
  std::set<UploadPtr> receiving DANNAN_GUARDED_BY(mutex);

  // Runs `call` unless stopped; says whether it ran. Clang's thread-safety analysis does not see the
  // lock inside `call`, so what touches a guarded member takes the lock in plain sight instead.
  template <class Call>
  bool unless_stopped(Call&& call) {
    dannan::contract::Lock lock(mutex);
    if (stopped) return false;
    call();
    return true;
  }

  // --- The request's head -----------------------------------------------------------------------

  struct Allowed {
    Target target;
    std::string key;
  };
  // What a PUT and a DELETE ask alike; nothing when it has been answered.
  std::optional<Allowed> allowed(const ExchangePtr& exchange) {
    std::shared_ptr<const names::Tenants> loaded;
    if (!unless_stopped([&] { loaded = tenants(); })) {
      try_again(*exchange, stopping);
      return std::nullopt;
    }
    auto target = read_target(exchange, std::move(loaded), options.line_bytes);
    if (!target) return std::nullopt;
    const auto& head = exchange->head();
    auto check = check_upload_key(lines(head, Field::authorization), target->tenant, *target->record, target->path);
    if (check.end != KeyEnd::granted) {
      target->reply.respond(key_refused(check.end));
      return std::nullopt;
    }
    for (const auto name : {Field::if_match, Field::if_none_match, Field::if_unmodified_since})
      if (head.count(name) != 0) {
        target->reply.refuse(Status::not_implemented, "a conditional write is not offered");
        return std::nullopt;
      }
    return Allowed{std::move(*target), std::move(check.key)};
  }

  void put(const ExchangePtr& exchange) {
    auto asked = allowed(exchange);
    if (!asked) return;
    const auto reply = asked->target.reply;
    const auto& head = exchange->head();
    const auto& tenant = *asked->target.record;
    if (head.count(Field::content_range) != 0) return reply.refuse(Status::bad_request, "a PUT is of the whole file, with no Content-Range");
    if (head.count(Field::content_encoding) != 0) return reply.refuse(Status::unsupported_media_type, "a file is stored without a Content-Encoding");

    // RFC 9112 6.1 to 6.3: a length given ahead, or a body sent in chunks whose length is what
    // arrives, up to the most an upload may be; with neither there is no body to store.
    const auto lengths = lines(head, Field::content_length);
    const auto codings = lines(head, Field::transfer_encoding);
    const auto most = std::min(tenant.upload_max, options.extent_bytes);
    auto upload = std::make_shared<Upload>(reply);
    if (!codings.empty()) {
      if (!lengths.empty()) return reply.refuse(Status::bad_request, "an upload gives a Content-Length or a Transfer-Encoding, not both");
      if (codings.size() != 1 || !is_chunked(codings.front())) return reply.refuse(Status::not_implemented, "the only transfer coding taken is chunked");
      upload->chunked = true;
      upload->length = most;
    } else {
      if (lengths.empty()) return reply.refuse(Status::length_required, "an upload gives its Content-Length or is sent in chunks");
      const auto text = lengths.front();
      const auto read = std::from_chars(text.data(), text.data() + text.size(), upload->length);
      const bool number = read.ec != std::errc::invalid_argument && read.ptr == text.data() + text.size();
      if (lengths.size() != 1 || !number) return reply.refuse(Status::bad_request, "the Content-Length is not one number");
      if (read.ec == std::errc::result_out_of_range || upload->length > most)
        return reply.refuse(Status::payload_too_large, "the file is larger than is taken here");
    }

    auto digest = read_digest(lines(head, "Content-Digest"), lines(head, "Digest"), options.line_bytes);
    if (!digest.refused.empty()) return reply.refuse(Status::bad_request, digest.refused);
    upload->asked = digest.sha256;

    const auto types = lines(head, Field::content_type);
    auto& entry = upload->entry;
    entry.media_type = types.empty() ? "application/octet-stream" : std::string(types.front());
    entry.content.id.assign(upload->sha256.bytes.size(), 0);
    entry.content.length = upload->length;
    auto cache = read_cache_control(lines(head, Field::cache_control), options.line_bytes);
    if (!cache.refused.empty()) return reply.refuse(Status::bad_request, cache.refused);
    entry.cache = cache.policy.value_or(names::CachePolicy{.inherit = true});
    entry.principal = "key:" + asked->key;
    entry.upload = new_id();
    if (types.size() > 1 || !is_media_type(entry.media_type)) return reply.refuse(Status::bad_request, "the Content-Type is not one media type");
    if (entry.media_type.size() > options.line_bytes) return reply.refuse(Status::bad_request, "the Content-Type is longer than is taken here");
    try {
      names::encode(entry);
    } catch (const names::BadEntry&) {
      return reply.refuse(Status::bad_request, "the Content-Type is longer than is stored");
    }

    upload->principal = asked->target.tenant + "/" + entry.principal;
    upload->level = level_of(tenant.durability);
    upload->tenant = std::move(asked->target.tenant);
    upload->path = std::move(asked->target.path);

    const auto spaces = names.states();
    const auto space = spaces.find(upload->tenant);
    if (space == spaces.end() || !space->second.writable) return reply.try_again("the tenant's paths are still being read");
    if (space->second.entries < tenant.entries_max) return admit(upload);
    const bool asking = unless_stopped([&] {
      names.lookup(upload->tenant, upload->path, executor, [self = shared_from_this(), upload](names::Lookup found) { self->looked_up(upload, found); });
    });
    if (!asking) reply.try_again(stopping);
  }

  // The tenant holds all the paths it may: only one already there can be written. A lookup may have
  // found the index beneath the path, or the tenant's fallback, in its place: each is another path.
  void looked_up(const UploadPtr& upload, const names::Lookup& found) {
    using names::LookupOutcome;
    if (found.outcome == LookupOutcome::unavailable) return upload->reply.try_again("the path cannot be looked up now");
    if ((found.outcome == LookupOutcome::found || found.outcome == LookupOutcome::refused) && found.key == upload->path) return admit(upload);
    full(upload);
  }
  void full(const UploadPtr& upload) { upload->reply.refuse(Status::insufficient_storage, "the tenant holds all the paths it may"); }

  // --- The body, to the spool -------------------------------------------------------------------

  void admit(const UploadPtr& upload) {
    Spool::Admission admission;
    if (!unless_stopped([&] { admission = spool.admit(upload->principal, upload->length, upload->chunked ? Spool::Length::at_most : Spool::Length::exact); }))
      return upload->reply.try_again(stopping);
    switch (admission.why) {
      case Spool::Refused::none:
        upload->body = std::move(admission.body);
        return receive(upload);
      case Spool::Refused::too_large:
        return upload->reply.refuse(Status::payload_too_large, "the file is larger than is taken here");
      case Spool::Refused::principal_full: {
        auto out = plain(Status::too_many_requests, "this key's uploads under way leave no room for another");
        out.headers.set(Field::retry_after, "1");
        return upload->reply.respond(std::move(out));
      }
      case Spool::Refused::not_ready:
      case Spool::Refused::full:
        return upload->reply.try_again("there is no room for an upload now");
    }
  }

  void receive(const UploadPtr& upload) {
    {
      dannan::contract::Lock lock(mutex);
      if (!stopped) {
        receiving.insert(upload);
        upload->reply.exchange().read_body(options.piece_bytes, [self = shared_from_this(), upload](std::optional<std::string> piece, std::string why) {
          self->received(upload, std::move(piece), why);
        });
        return;
      }
    }
    fail(upload, Status::service_unavailable, stopping);
  }
  void received(const UploadPtr& upload, std::optional<std::string> piece, const std::string& why) {
    {
      dannan::contract::Lock lock(mutex);
      if (receiving.erase(upload) == 0) return;  // stop() has answered it
    }
    if (!piece) return log.info(upload->path + ": the upload ended before its body did: " + why);  // the connection is done
    if (piece->empty()) return whole(upload);
    append(upload, std::move(*piece));
  }

  void append(const UploadPtr& upload, std::string piece) {
    if (piece.size() > upload->length - upload->received) {
      if (upload->chunked) return fail(upload, Status::payload_too_large, "the file is larger than is taken here");
      return fail(upload, Status::bad_request, "the body is not the length it was said to be");
    }
    upload->received += piece.size();
    const bool appending = unless_stopped([&] {
      upload->body->append(std::move(piece), executor, [self = shared_from_this(), upload](Spool::Ended ended) {
        if (ended.end == SpoolEnd::done) return self->receive(upload);
        self->log.warn(upload->path + ": the upload was not spooled: " + ended.why);
        self->fail(upload, Status::service_unavailable, not_stored);
      });
    });
    if (!appending) fail(upload, Status::service_unavailable, stopping);
  }

  void whole(const UploadPtr& upload) {
    if (!upload->chunked && upload->received != upload->length) return fail(upload, Status::bad_request, "the body is not the length it was said to be");
    upload->sha256 = upload->body->finish();
    upload->length = upload->received;
    upload->entry.content.length = upload->received;
    if (upload->asked && *upload->asked != upload->sha256) return fail(upload, Status::bad_request, "the body is not what its digest says");
    auto& entry = upload->entry;
    entry.content.id.assign(upload->sha256.bytes.begin(), upload->sha256.bytes.end());
    entry.content.sha256 = upload->sha256.bytes;
    entry.modified = static_cast<int64_t>(wall.unix_ms() / 1000);
    upload->until = time.now() + options.write_deadline;
    bool taken = false;
    {
      dannan::contract::Lock lock(mutex);
      taken = !stopped;
      if (taken) waiting.push_back(upload);
    }
    if (!taken) return fail(upload, Status::service_unavailable, stopping);
    next();
  }

  // Before an upload has a place, and its answer when it has none.
  void fail(const UploadPtr& upload, Status status, std::string_view reason) {
    upload->body.reset();
    if (status == Status::service_unavailable) return upload->reply.try_again(reason);
    upload->reply.refuse(status, reason);
  }

  // --- The write and its commit, in a place ----------------------------------------------------

  // Gives the first in line a place, if there is one.
  void next() {
    UploadPtr upload;
    {
      dannan::contract::Lock lock(mutex);
      if (stopped || waiting.empty() || writing == options.writing_max) return;
      ++writing;
      upload = std::move(waiting.front());
      waiting.pop_front();
    }
    load(upload);
  }
  // Gives the place back. Posted on, so that a line of uploads all too late is not a deep stack.
  void leave() {
    {
      dannan::contract::Lock lock(mutex);
      --writing;
    }
    asio::post(executor, [self = shared_from_this()] { self->next(); });
  }
  void give_up(const UploadPtr& upload, Status status, std::string_view reason) {
    fail(upload, status, reason);
    leave();
  }

  // What is left of the upload's time; none when there is nothing.
  std::optional<std::chrono::milliseconds> left(const Upload& upload) const {
    const auto rest = std::chrono::duration_cast<std::chrono::milliseconds>(upload.until - time.now());
    if (rest <= std::chrono::milliseconds::zero()) return std::nullopt;
    return rest;
  }
  void late(const UploadPtr& upload) {
    log.warn(upload->path + ": the upload was not stored within its deadline");
    give_up(upload, Status::service_unavailable, not_stored);
  }

  void load(const UploadPtr& upload) {
    ++upload->tries;
    if (!left(*upload)) return late(upload);
    if (upload->length == 0) return write(upload, {});
    const bool reading = unless_stopped([&] {
      upload->body->read(0, upload->length, executor, [self = shared_from_this(), upload](Spool::ReadBack read) {
        if (read.end == SpoolEnd::done) return self->write(upload, std::move(read.bytes));
        self->log.warn(upload->path + ": the upload was not read back from the spool: " + read.why);
        self->give_up(upload, Status::service_unavailable, not_stored);
      });
    });
    if (!reading) give_up(upload, Status::service_unavailable, stopping);
  }

  void write(const UploadPtr& upload, dagda::store::Bytes bytes) {
    const auto rest = left(*upload);
    if (!rest) return late(upload);
    dagda::WriteOptions how;
    how.ack_level = upload->level;
    how.deadline = *rest;
    how.cancelled = cancelled;
    bool begun = false;
    try {
      begun = unless_stopped([&] {
        store.objects().write(upload->sha256, std::move(bytes), how, executor,
                              [self = shared_from_this(), upload](dagda::store::WriteEvidence written) { self->was_written(upload, std::move(written)); });
      });
    } catch (const std::runtime_error& why) {
      log.error(upload->path + ": what the spool gave back was refused by the store: " + why.what());
      return give_up(upload, Status::internal_server_error, "the upload could not be stored");
    }
    if (!begun) give_up(upload, Status::service_unavailable, stopping);
  }

  void was_written(const UploadPtr& upload, dagda::store::WriteEvidence written) {
    // P3.3: a majority of the object's set at `replicated` and at `durable`, as a level that counts only the members it
    // can see is met by one copy where this node sees no other. One is all that `persisted` asks for.
    const auto spread = spread_of(written);
    const auto needed = upload->level == dagda::Durability::persisted ? 1 : spread.sought / 2 + 1;
    if (!written.met || written.cancelled || spread.held < needed) {
      log.warn(upload->path + ": the object is short of the copies its tenant asks for" + copies_of(written));
      if (written.cancelled) return give_up(upload, Status::service_unavailable, not_stored);
      return give_up(upload, Status::service_unavailable, not_confirmed(spread, upload->level));
    }
    upload->written = std::move(written);
    if (!left(*upload)) return late(upload);
    const bool begun = unless_stopped([&] {
      names.put(upload->tenant, upload->path, upload->entry, upload->base, executor,
                [self = shared_from_this(), upload](names::PathWrite made) { self->was_committed(upload, made); });
    });
    if (!begun) give_up(upload, Status::service_unavailable, stopping);
  }

  void was_committed(const UploadPtr& upload, const names::PathWrite& made) {
    using names::WriteOutcome;
    switch (made.outcome) {
      case WriteOutcome::committed: {
        const auto spread = spread_of(upload->written);
        if (spread.is_short()) log.warn(upload->path + ": stored, and not every member that is to hold it is known to" + copies_of(upload->written));
        upload->body.reset();
        answer(upload->reply, made.replaced ? Status::ok : Status::created, told(*upload, made), entity_tag(upload->entry), spread);
        return leave();
      }
      case WriteOutcome::full:
        return give_up(upload, Status::insufficient_storage, "the tenant holds all the paths it may");
      case WriteOutcome::unfinished:
        // Whatever the reason, the object is written again first, so that the commit finds it. It may
        // have landed all the same, so the next is held to what this one was conditioned on: a write or
        // a DELETE since is not undone.
        if (!upload->base) upload->base = made.base;
        log.warn(upload->path + ": try " + std::to_string(upload->tries) + " of its commit did not finish: " + made.why);
        if (!made.evidence.stopped && upload->tries < options.tries_max) return load(upload);
        return give_up(upload, Status::service_unavailable, not_stored);
      case WriteOutcome::unavailable:
        log.warn(upload->path + ": the path was not written: " + made.why);
        return give_up(upload, Status::service_unavailable, not_stored);
    }
  }

  static json::object told(const Upload& upload, const names::PathWrite& made) {
    json::array copies;
    for (const auto& copy : upload.written.replicas)
      copies.push_back(json::object{{"node", to_string(copy.node)}, {"state", dagda::store::replica_state_name(copy.state)}});
    return {{"path", upload.path},
            {"length", upload.length},
            {"sha256", hex(upload.sha256)},
            {"version", version_of(made.version)},
            {"write", json::object{{"durability", dagda::store::durability_name(upload.written.ack_level)}, {"copies", std::move(copies)}}}};
  }

  // --- Delete -----------------------------------------------------------------------------------

  void remove(const ExchangePtr& exchange) {
    const auto asked = allowed(exchange);
    if (!asked) return;
    const auto reply = asked->target.reply;
    const auto path = asked->target.path;
    const bool begun = unless_stopped([&] {
      names.remove(asked->target.tenant, path, executor, [self = shared_from_this(), reply, path](names::PathWrite made) {
        if (made.outcome == names::WriteOutcome::committed)
          return answer(reply, Status::ok, json::object{{"path", path}, {"version", version_of(made.version)}});
        self->log.warn(path + ": the path was not removed: " + made.why);
        reply.try_again("the path cannot be removed now");
      });
    });
    if (!begun) reply.try_again(stopping);
  }

  void stop() {
    std::deque<UploadPtr> dropped;
    std::set<UploadPtr> unread;
    {
      dannan::contract::Lock lock(mutex);
      stopped = true;
      dropped.swap(waiting);
      unread.swap(receiving);
    }
    cancelled->store(true);
    for (const auto& upload : dropped) fail(upload, Status::service_unavailable, stopping);
    for (const auto& upload : unread) fail(upload, Status::service_unavailable, stopping);
  }
};

Uploads::Uploads(dagda::Context& store, names::Namespace& names, Spool& spool, CurrentTenants tenants, asio::any_io_executor executor,
                 const dannan::contract::TimeSource& time, const dannan::contract::WallClock& wall, NewUploadId new_id, dannan::status::ScopedLogger log,
                 UploadsOptions options)
    : _core(std::make_shared<Core>(store, names, spool, std::move(tenants), std::move(executor), time, wall, std::move(new_id), std::move(log), options)) {}

Uploads::~Uploads() { stop(); }

void Uploads::add_routes(dannan::http::Router& router) {
  dannan::http::RouteOptions bounds;
  bounds.body_limit = _core->options.extent_bytes;
  bounds.idle = _core->options.idle;
  router.add(Verb::put, "/{path...}", [core = _core](ExchangePtr exchange) { core->put(exchange); }, bounds);
  router.add(Verb::delete_, "/{path...}", [core = _core](ExchangePtr exchange) { core->remove(exchange); }, bounds);
}

void Uploads::stop() { _core->stop(); }

}  // namespace aonbharr::serve
