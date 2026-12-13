//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/serve/spool.h"

#include <algorithm>
#include <atomic>
#include <boost/asio/post.hpp>
#include <map>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "dannan/contract/thread_safety.h"
#include "dannan/sched/work.h"

namespace aonbharr::serve {

namespace asio = boost::asio;
namespace storage = dannan::storage;
using dannan::contract::Lock;
using dannan::contract::Mutex;
using dannan::sched::FrameType;
using dannan::sched::WorkContext;
using dannan::sched::WorkerPool;

namespace {

constexpr std::string_view name_prefix = "upload-";

bool is_spool_name(std::string_view name) {
  if (!name.starts_with(name_prefix) || name.size() == name_prefix.size()) return false;
  return std::ranges::all_of(name.substr(name_prefix.size()), [](char c) { return c >= '0' && c <= '9'; });
}

// `result` as the disk's refusal or failure.
template <class Result>
void fail(Result& result, const storage::Error& error) {
  result.end = error.kind == storage::ErrorClass::no_room ? SpoolEnd::no_room : SpoolEnd::failed;
  result.why = storage::describe(error);
}

}  // namespace

struct Spool::Core {
  Core(storage::FileSystem& files_in, WorkerPool& workers_in, const dannan::contract::TimeSource& time_in, dannan::status::ScopedLogger log_in,
       SpoolOptions options_in)
      : files(files_in), workers(workers_in), time(time_in), log(std::move(log_in)), options(std::move(options_in)) {}

  // Runs `work`, a function of no arguments that gives a Result, on a worker, and posts what it
  // gave, or why it did not run, to `executor`.
  template <class Result, class Work>
  void run(Work work, std::atomic_bool* dropped, asio::any_io_executor executor, dannan::contract::UniqueFunction<void(Result)> done) {
    // Written by the worker, read by the completion, which is posted after it.
    auto result = std::make_shared<Result>();
    auto told = std::make_shared<dannan::contract::UniqueFunction<void(Result)>>(std::move(done));
    const WorkContext context(FrameType::foreground, time.now() + options.deadline, dropped, "spool");
    const auto submitted = workers.submit(
        context, [result, work = std::move(work)](WorkerPool::Turn&) mutable { *result = work(); }, executor,
        [result, told](WorkerPool::Ended ended) {
          if (ended.how == WorkerPool::End::faulted) {
            result->end = SpoolEnd::failed;
            result->why = "the spool's work threw: " + ended.fault;
          } else if (ended.how != WorkerPool::End::ran) {
            result->end = SpoolEnd::unavailable;
            result->why = std::string("the spool's work did not run: ") + dannan::sched::end_name(ended.how);
          }
          (*told)(std::move(*result));
        });
    if (submitted.accepted) return;
    result->end = SpoolEnd::unavailable;
    result->why = std::string("the workers took no more: ") + dannan::sched::refused_name(submitted.why);
    asio::post(executor, [result, told] { (*told)(std::move(*result)); });
  }

  // On a worker.
  Emptied empty_directory() {
    Emptied out;
    if (const auto made = files.make_directories(options.directory); !made) return fail(out, made.error()), out;
    const auto listed = files.list(options.directory);
    if (!listed) return fail(out, listed.error()), out;
    // Everything is looked at before anything is removed.
    for (const auto& entry : listed.value()) {
      if (entry.type == storage::EntryType::file && is_spool_name(entry.name)) continue;
      out.why = options.directory.string() + " holds " + entry.name + ", which no spool made";
      return out;
    }
    for (const auto& entry : listed.value()) {
      if (const auto removed = files.remove(options.directory / entry.name); !removed) return fail(out, removed.error()), out;
      ++out.removed;
    }
    out.end = SpoolEnd::done;
    return out;
  }

  // Never all of a principal's charge while one of its bodies still holds some.
  void give_back(const std::string& principal, std::uint64_t charge) {
    if (charge == 0) return;
    const Lock lock(mutex);
    used -= charge;
    const auto found = principals.find(principal);
    found->second -= charge;
    if (found->second == 0) principals.erase(found);
  }

  storage::FileSystem& files;
  WorkerPool& workers;
  const dannan::contract::TimeSource& time;
  const dannan::status::ScopedLogger log;
  const SpoolOptions options;

  enum class Phase : std::uint8_t { idle, emptying, ready };
  mutable Mutex mutex;
  Phase phase DANNAN_GUARDED_BY(mutex) = Phase::idle;
  std::uint64_t used DANNAN_GUARDED_BY(mutex) = 0;
  std::map<std::string, std::uint64_t> principals DANNAN_GUARDED_BY(mutex);
  std::uint64_t next_name DANNAN_GUARDED_BY(mutex) = 0;
};

struct Spool::Body::State {
  // What the disk work touches: one operation at a time, on the worker that has it, and kept by
  // that worker until it is done with it. The last to let go closes the file and gives back what
  // the body took.
  struct Held {
    Held(std::shared_ptr<Core> core_in, std::string principal_in, std::uint64_t charge_in, std::string name_in)
        : core(std::move(core_in)), principal(std::move(principal_in)), charge(charge_in), name(std::move(name_in)) {}
    Held(const Held&) = delete;
    Held& operator=(const Held&) = delete;
    ~Held() {
      file.reset();
      core->give_back(principal, charge);
    }

    Ended append(const std::string& piece) {
      Ended out;
      const std::span bytes(reinterpret_cast<const std::uint8_t*>(piece.data()), piece.size());
      if (const auto opened = open(); !opened) {
        fail(out, opened.error());
      } else if (const auto written = file->append(bytes); !written) {
        fail(out, written.error());
      } else {
        hasher.update(bytes);
        out.end = SpoolEnd::done;
      }
      log(out.end, out.why);
      return out;
    }
    ReadBack read(std::uint64_t offset, std::size_t size) {
      ReadBack out;
      out.bytes.resize(size);
      std::size_t got = 0;
      while (got < size) {
        const auto more = file->read_at(offset + got, std::span(out.bytes).subspan(got));
        if (!more) {
          fail(out, more.error());
          break;
        }
        if (more.value() == 0) {
          out.why = "the spooled body is shorter than what was written to it";
          break;
        }
        got += more.value();
      }
      if (got == size)
        out.end = SpoolEnd::done;
      else
        out.bytes.clear();
      log(out.end, out.why);
      return out;
    }

    const std::shared_ptr<Core> core;
    const std::string principal;
    // Lowered only by finish(), with no operation running; read when the last holder lets go.
    std::uint64_t charge;
    const std::string name;
    std::unique_ptr<storage::File> file;
    dannan::identity::Sha256Hasher hasher;

   private:
    // Makes the file and takes its name away, once.
    storage::Result<void> open() {
      if (file) return {};
      const auto path = core->options.directory / name;
      auto made = core->files.open(path, storage::OpenMode::creating(true));
      if (!made) return made.error();
      file = std::move(made).value();
      return core->files.remove(path);
    }
    void log(SpoolEnd end, const std::string& why) const {
      if (end == SpoolEnd::no_room) core->log.warn("the spool's disk is full: " + why);
      if (end == SpoolEnd::failed) core->log.error("the spool failed: " + why);
    }
  };
  // What the body and its completions share.
  struct Turn {
    std::atomic_bool dropped{false};
    bool running = false;
    bool broken = false;
  };

  State(std::shared_ptr<Held> held_in, std::uint64_t length_in, Length kind_in) : held(std::move(held_in)), length(length_in), kind(kind_in) {}

  void check_turn() const {
    if (turn->running) throw std::logic_error("the spooled body has an operation running");
    if (turn->broken) throw std::logic_error("the spooled body failed and can only be dropped");
  }
  template <class Result, class Work>
  void run(Work work, asio::any_io_executor executor, dannan::contract::UniqueFunction<void(Result)> done) {
    turn->running = true;
    used_disk = true;
    // The work lets go of the file before its completion is posted, so a body dropped meanwhile is
    // closed on the worker.
    held->core->template run<Result>(
        [held = held, work = std::move(work)]() mutable {
          const auto mine = std::move(held);
          return work(*mine);
        },
        &turn->dropped, std::move(executor),
        [turn = turn, done = std::move(done)](Result result) mutable {
          turn->running = false;
          turn->broken = result.end != SpoolEnd::done;
          done(std::move(result));
        });
  }

  std::shared_ptr<Held> held;
  const std::shared_ptr<Turn> turn = std::make_shared<Turn>();
  std::uint64_t length;  // what was admitted, and once finished at_most, what was appended
  const Length kind;
  std::uint64_t appended = 0;
  bool finished = false;
  bool used_disk = false;
};

Spool::Body::Body(std::unique_ptr<State> state) : _state(std::move(state)) {}

Spool::Body::~Body() {
  _state->turn->dropped = true;
  if (!_state->used_disk) return;
  // The file is closed by a worker, as freeing a large one takes time; refused, it is closed here.
  auto& workers = _state->held->core->workers;
  workers.submit(WorkContext(FrameType::foreground, {}, nullptr, "spool close"), [held = std::move(_state->held)](WorkerPool::Turn&) mutable { held.reset(); });
}

std::uint64_t Spool::Body::length() const noexcept { return _state->length; }

void Spool::Body::append(std::string piece, asio::any_io_executor executor, Done<Ended> done) {
  _state->check_turn();
  if (_state->finished) throw std::logic_error("the spooled body is finished");
  if (piece.size() > _state->length - _state->appended) throw std::length_error("a spooled body is longer than it was admitted for");
  _state->appended += piece.size();
  _state->run<Ended>([piece = std::move(piece)](State::Held& held) { return held.append(piece); }, std::move(executor), std::move(done));
}

dannan::identity::Hash256 Spool::Body::finish() {
  _state->check_turn();
  if (_state->finished) throw std::logic_error("the spooled body is finished");
  if (_state->kind == Length::exact && _state->appended != _state->length) throw std::logic_error("the spooled body is not all here");
  _state->finished = true;
  if (_state->kind == Length::at_most) {
    _state->length = _state->appended;
    auto& held = *_state->held;
    const auto keeps = std::max(_state->appended, spool_charge_min_bytes);
    held.core->give_back(held.principal, held.charge - keeps);
    held.charge = keeps;
  }
  return _state->held->hasher.finish();
}

void Spool::Body::read(std::uint64_t offset, std::size_t size, asio::any_io_executor executor, Done<ReadBack> done) {
  _state->check_turn();
  if (offset > _state->appended || size > _state->appended - offset) throw std::out_of_range("a read past what the spooled body holds");
  if (size == 0) {
    ReadBack nothing;
    nothing.end = SpoolEnd::done;
    asio::post(executor, [nothing = std::move(nothing), done = std::move(done)]() mutable { done(std::move(nothing)); });
    return;
  }
  _state->run<ReadBack>([offset, size](State::Held& held) { return held.read(offset, size); }, std::move(executor), std::move(done));
}

Spool::Spool(storage::FileSystem& files, WorkerPool& workers, const dannan::contract::TimeSource& time, dannan::status::ScopedLogger log,
             SpoolOptions options) {
  if (!options.directory.is_absolute()) throw std::invalid_argument("the spool's directory must be an absolute path");
  if (options.principal_max_bytes < spool_charge_min_bytes) throw std::invalid_argument("a principal's spool bound is below what one body takes");
  if (options.max_bytes < options.principal_max_bytes) throw std::invalid_argument("the spool's bound is below a principal's");
  if (options.deadline <= std::chrono::milliseconds(0)) throw std::invalid_argument("the spool's deadline must be more than nothing");
  _core = std::make_shared<Core>(files, workers, time, std::move(log), std::move(options));
}

Spool::~Spool() = default;

void Spool::empty(asio::any_io_executor executor, Done<Emptied> done) {
  {
    const Lock lock(_core->mutex);
    if (_core->phase != Core::Phase::idle) throw std::logic_error("the spool is emptied once");
    _core->phase = Core::Phase::emptying;
  }
  _core->run<Emptied>([core = _core] { return core->empty_directory(); }, nullptr, std::move(executor),
                      [core = _core, done = std::move(done)](Emptied emptied) mutable {
                        const bool ready = emptied.end == SpoolEnd::done;
                        {
                          const Lock lock(core->mutex);
                          core->phase = ready ? Core::Phase::ready : Core::Phase::idle;
                        }
                        if (!ready)
                          core->log.error("the spool's directory was not emptied: " + emptied.why);
                        else if (emptied.removed > 0)
                          core->log.warn("removed " + std::to_string(emptied.removed) + " unfinished uploads a crash left");
                        done(std::move(emptied));
                      });
}

Spool::Admission Spool::admit(const std::string& principal, std::uint64_t length, Length kind) {
  const auto charge = std::max(length, spool_charge_min_bytes);
  std::string name(name_prefix);
  {
    const Lock lock(_core->mutex);
    const auto& options = _core->options;
    if (_core->phase != Core::Phase::ready) return {nullptr, Refused::not_ready};
    if (charge > options.principal_max_bytes) return {nullptr, Refused::too_large};
    const auto found = _core->principals.find(principal);
    const auto held = found == _core->principals.end() ? 0 : found->second;
    if (charge > options.principal_max_bytes - held) return {nullptr, Refused::principal_full};
    if (charge > options.max_bytes - _core->used) return {nullptr, Refused::full};
    _core->principals[principal] += charge;
    _core->used += charge;
    name += std::to_string(_core->next_name++);
  }
  auto held = std::make_shared<Body::State::Held>(_core, principal, charge, std::move(name));
  return {std::unique_ptr<Body>(new Body(std::make_unique<Body::State>(std::move(held), length, kind))), Refused::none};
}

std::uint64_t Spool::used() const {
  const Lock lock(_core->mutex);
  return _core->used;
}

}  // namespace aonbharr::serve
