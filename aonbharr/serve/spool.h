//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Where an upload's body waits until all of it is here, so a slow client holds disk and one piece,
// not an extent of memory. The design is the note TODO/2026-12-07-namespace-and-entries.md, "The
// spool".
//
// A body's whole length is taken from two bounds, its principal's and the overall one, before its
// first byte is read, so no upload fails half way because another came. What it took goes back
// once its file is closed. Every body takes at least `spool_charge_min_bytes`, so the bounds also
// limit the files open and the principals remembered. A body whose length is known only at its end
// (RFC 9112 7.1, sent in chunks) takes the most it may be, and gives back what it did not use when
// it is finished.
//
// A body's file is made by its first append and its name removed at once, the file staying open: it
// goes when the body does, however the process ends. A crash between the two leaves a name, so the
// directory is emptied before anything is admitted, and what was removed is counted (discipline 3).
// Only names the spool makes are removed: any other is refused, as the directory is then not ours.
// Nothing is synced, as a spool is not kept over a crash.
//
// Disk work and hashing run on the worker pool given, as foreground work with a deadline (law 2);
// each completion is posted to the executor the caller passed, once, also when the body has been
// dropped meanwhile. Nothing here waits on the disk but the pool's workers, except that a file is
// closed where its body is dropped if the pool takes no more work.
//
// Lifecycle: the composition root makes it once the node has started and calls empty(). The file
// system, the pool and the time source outlive it and every body it admitted.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "dagda/store/object_id.h"
#include "dannan/contract/time_source.h"
#include "dannan/contract/unique_function.h"
#include "dannan/identity/crypto.h"
#include "dannan/sched/worker_pool.h"
#include "dannan/status/log.h"
#include "dannan/storage/file_system.h"

namespace aonbharr::serve {

// The least a body takes from the bounds.
inline constexpr std::uint64_t spool_charge_min_bytes = 4096;

struct SpoolOptions {
  dannan::storage::Path directory;  // the spool's alone
  // Each at least spool_charge_min_bytes, the principal's no more than the overall one.
  std::uint64_t max_bytes = 0;
  std::uint64_t principal_max_bytes = 0;
  std::chrono::milliseconds deadline{10000};  // of each operation, its wait for a worker included
};

// How an operation ended.
enum class SpoolEnd : std::uint8_t {
  done,
  no_room,      // the disk is full
  unavailable,  // the pool took no more work or had stopped, or the deadline passed first
  failed,       // the disk failed, or the directory is not a spool's
};

class Spool {
 public:
  enum class Refused : std::uint8_t {
    none,
    not_ready,       // the directory is not emptied yet
    too_large,       // past the principal's bound by itself: it would never be admitted
    principal_full,  // the principal's bodies leave no room for it
    full,            // everyone's do
  };

  // Whether an admitted length is the body's own or only the most it may be.
  enum class Length : std::uint8_t { exact, at_most };

  struct Ended {
    SpoolEnd end = SpoolEnd::failed;
    std::string why;  // empty when done
  };
  struct Emptied {
    SpoolEnd end = SpoolEnd::failed;
    std::uint64_t removed = 0;
    std::string why;
  };
  struct ReadBack {
    SpoolEnd end = SpoolEnd::failed;
    dagda::store::Bytes bytes;
    std::string why;
  };
  template <class T>
  using Done = dannan::contract::UniqueFunction<void(T)>;

  // One upload's body. Single owner: one operation at a time, the next once the last has completed.
  // After one that did not end `done` the body can only be dropped. A call out of turn throws
  // std::logic_error.
  class Body {
   public:
    // Gives up an operation still waiting for a worker.
    ~Body();
    Body(const Body&) = delete;
    Body& operator=(const Body&) = delete;

    // The length admitted, and once finished what was appended.
    std::uint64_t length() const noexcept;
    // Writes `piece` at the end. Throws std::length_error past the length admitted.
    void append(std::string piece, boost::asio::any_io_executor executor, Done<Ended> done);
    // The SHA-256 of the body, once, when all of its length has been appended, or for a length
    // admitted `at_most` whatever was; the charge then shrinks to what it holds. Waits on nothing.
    dannan::identity::Hash256 finish();
    // `size` bytes from `offset`, all of them or not `done`. Throws std::out_of_range past what has
    // been appended.
    void read(std::uint64_t offset, std::size_t size, boost::asio::any_io_executor executor, Done<ReadBack> done);

   private:
    friend class Spool;
    struct State;
    explicit Body(std::unique_ptr<State> state);
    std::unique_ptr<State> _state;
  };

  struct Admission {
    std::unique_ptr<Body> body;  // null when refused
    Refused why = Refused::none;
  };

  // Throws std::invalid_argument for options out of bounds.
  Spool(dannan::storage::FileSystem& files, dannan::sched::WorkerPool& workers, const dannan::contract::TimeSource& time, dannan::status::ScopedLogger log,
        SpoolOptions options);
  ~Spool();
  Spool(const Spool&) = delete;
  Spool& operator=(const Spool&) = delete;

  // Makes the directory if it is absent and removes what a crash left. Called until it ends `done`,
  // then never again; a call while one runs or after that throws std::logic_error.
  void empty(boost::asio::any_io_executor executor, Done<Emptied> done);
  // Takes `length` from the bounds, or says why not; `at_most`, the body may be shorter. Any
  // thread; one lock, held for no wait.
  Admission admit(const std::string& principal, std::uint64_t length, Length kind = Length::exact);
  // What the bodies admitted hold of the overall bound. Any thread.
  std::uint64_t used() const;

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::serve
