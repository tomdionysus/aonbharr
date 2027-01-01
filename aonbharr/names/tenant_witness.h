//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Asks every member of the agreed roster what it holds of one tenant's record, and answers the same
// question for them (names/tenant_holding.h). A tenant's change asks before it writes and again after
// (names/tenant_intake.h): a write is finished once its writer alone holds it.
//
// A node asked catches up with its own peers first, so its answer is never older than the question.
// It answers nobody outside its agreed roster, and reads only. A member that the roster has dropped,
// that fails or that does not answer in time is silent, and named with the reason. A member that is
// departed, stood down by the operator (node/stand_down.h) or gone by its own word, is not asked.

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "aonbharr/names/tenant_holding.h"
#include "dagda/context.h"
#include "dannan/context.h"

namespace aonbharr::names {

// The name gives the type its number on the wire, so a new name is a new message.
inline constexpr const char* tenant_question_name = "aonbharr/tenant_question";
inline constexpr dannan::net::MessageType tenant_question_type = dannan::net::message_type(tenant_question_name);

struct TenantAsked {
  std::string failed;  // why this node could not look at the record itself; empty when it did
  TenantAnswers answers;
  std::optional<dagda::heads::Register> record;  // as this node holds it
};

// Thread-safe; each call waits on nothing but stop(). `store`, `nodes` and `routes` outlive it.
class TenantWitness {
 public:
  // Registers the question; on every node, before it starts.
  static void add_route(dannan::Routes& routes);

  // Answers from now on. `deadline` is of each question, the node's own look included.
  TenantWitness(dagda::Context& store, const dannan::Nodes& nodes, dannan::Routes& routes, boost::asio::any_io_executor executor,
                std::chrono::milliseconds deadline = std::chrono::seconds(10));
  ~TenantWitness();
  TenantWitness(const TenantWitness&) = delete;
  TenantWitness& operator=(const TenantWitness&) = delete;

  using Done = std::function<void(TenantAsked)>;
  // `done` is posted to `executor` once every member has answered or is silent; never after stop().
  // Throws BadTenant for what is not a tenant's id.
  void ask(const std::string& tenant, boost::asio::any_io_executor executor, Done done);

  // Idempotent. Waits for the questions being taken in, not for their answers: those are refused.
  void stop();

 private:
  struct Core;
  std::shared_ptr<Core> _core;
};

}  // namespace aonbharr::names
