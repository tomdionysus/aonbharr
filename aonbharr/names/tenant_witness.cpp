//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_witness.h"

#include <atomic>
#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <set>
#include <utility>

#include "aonbharr/names/adopt.h"
#include "aonbharr/names/tenant.h"
#include "aonbharr/names/tenant_entry.h"
#include "aonbharr/names/tenant_loader.h"

namespace aonbharr::names {

namespace asio = boost::asio;
namespace net = dannan::net;
using dannan::identity::NodeId;

namespace {

// One look at a tenant on this node.
struct Look {
  std::string failed;
  bool current = false;
  std::optional<dagda::heads::Register> record;
  std::set<NodeId> lags;  // not current: as TenantHolding says
  std::set<NodeId> unheard;
};

Look failed_look(std::string why) {
  Look out;
  out.failed = std::move(why);
  return out;
}

Look current_look(std::optional<dagda::heads::Register> record) {
  Look out;
  out.current = true;
  out.record = std::move(record);
  return out;
}

Look behind_look(const dagda::CaughtUp& with) {
  auto said = behind({}, with);
  Look out;
  out.lags = std::move(said.lags);
  out.unheard = std::move(said.unheard);
  return out;
}

// The agreed roster, and those of it that are departed: stood down, or gone by their own word.
struct Standing {
  std::set<NodeId> members;
  std::set<NodeId> departed;
};

Standing standing_of(const dannan::Nodes& nodes) {
  Standing out{nodes.members(), {}};
  for (const auto& id : nodes.partition().departed) out.departed.insert(id);
  return out;
}

TenantHolding holding(const Look& look, const Standing& standing) {
  TenantHolding out;
  out.roster = roster_digest(standing.members);
  out.departed = standing.departed;
  out.current = look.current;
  out.lags = look.lags;
  out.unheard = look.unheard;
  if (look.record) out.held = digest_of(*look.record);
  return out;
}

// One question to every member, on the strand.
struct Asking {
  TenantAsked asked;
  std::size_t waiting = 0;
  asio::any_io_executor executor;
  TenantWitness::Done done;

  void one_in() {
    if (--waiting > 0) return;
    asio::post(executor, [done = std::move(done), asked = std::move(asked)]() mutable { done(std::move(asked)); });
  }
};

}  // namespace

// Completions hold the core weakly, so one that lands after the witness is gone does nothing.
struct TenantWitness::Core : std::enable_shared_from_this<Core> {
  Core(dagda::Context& context, const dannan::Nodes& members, dannan::Routes& types, asio::any_io_executor executor, std::chrono::milliseconds bound)
      : store(context), nodes(members), routes(types), strand(asio::make_strand(std::move(executor))), deadline(bound) {}

  dagda::Context& store;
  const dannan::Nodes& nodes;
  dannan::Routes& routes;
  const asio::strand<asio::any_io_executor> strand;
  const std::chrono::milliseconds deadline;
  std::atomic<bool> stopped{false};

  template <class Fn>
  auto guarded(Fn fn) {
    return [weak = weak_from_this(), fn = std::move(fn)](auto result) mutable {
      const auto core = weak.lock();
      if (!core || core->stopped) return;
      fn(*core, std::move(result));
    };
  }

  // Each step has a quarter of the deadline, so that a peer's answer arrives inside its asker's.
  std::chrono::milliseconds step() const { return deadline / 4; }

  using Looked = std::function<void(Look)>;

  // A node that has just opened the space holds no head until a read stands on one, and a space no
  // node has written to answers no read of a register.
  void look(const std::string& tenant, Looked done) {
    const auto space = store.heads().id_of(tenants_space);
    if (!is_open_here(store, space, strand)) return done(failed_look(std::string(tenants_space) + " is not open here"));
    store.heads().caught_up(space, dagda::heads::Freshness::fresh, step(), strand, guarded([space, tenant, done](Core& core, dagda::CaughtUp with) {
                              if (!with.finished) return done(failed_look("asking the peers for " + std::string(tenants_space) + "'s head: " + with.why));
                              if (!with.caught_up) return done(behind_look(with));
                              core.read_head(space, tenant, done);
                            }));
  }
  void read_head(const dagda::heads::SpaceId& space, const std::string& tenant, Looked done) {
    store.heads().read(space, dagda::HeadRead::converged, step(), strand, guarded([space, tenant, done](Core& core, dagda::HeadReadEvidence read) {
                         if (!read.finished) return done(failed_look("reading " + std::string(tenants_space) + "'s head: " + read.why));
                         if (!read.view) return done(current_look({}));
                         core.read_record(space, tenant, done);
                       }));
  }
  void read_record(const dagda::heads::SpaceId& space, const std::string& tenant, Looked done) {
    store.registers().get(space, tenant, step(), strand, guarded([tenant, done](Core&, dagda::RegisterRead read) {
                            if (!read.finished) return done(failed_look("reading the tenant " + tenant + ": " + read.why));
                            if (!read.value && !read.siblings.empty()) return done(failed_look("the tenant " + tenant + " holds a removal beside a record"));
                            if (read.value) read.value->siblings = std::move(read.siblings);
                            done(current_look(std::move(read.value)));
                          }));
  }

  // On one of Dannan's workers.
  net::Handled asked(const dannan::membership::NodeRecord& peer, const net::Message& request, net::Answer& answer) {
    if (stopped) return net::Handled::failed(503, "stopping", "this node is stopping");
    if (!nodes.members().contains(peer.id)) return net::Handled::failed(403, "not_a_member", "the asker is not in this node's agreed roster");
    std::string tenant;
    try {
      tenant = decode_tenant_question(request.payload);
    } catch (const BadTenant& bad) {
      return net::Handled::failed(400, "bad_question", bad.what());
    }
    auto given = std::make_shared<net::Answer>(std::move(answer));
    asio::post(strand, [weak = weak_from_this(), tenant = std::move(tenant), given] {
      const auto core = weak.lock();
      if (!core || core->stopped) return;
      core->look(tenant, [given, weak](Look look) {
        const auto standing = weak.lock();
        if (!standing) return;
        if (!look.failed.empty()) return given->fail(503, "no_look", look.failed);
        (*given)({net::message::ok, encode(holding(look, standing_of(standing->nodes))), {}});
      });
    });
    return net::Handled::deferred();
  }

  void ask(const std::string& tenant, asio::any_io_executor executor, Done done) {
    const auto question = encode_tenant_question(tenant);
    // A departed member is not asked: it cannot answer, and the operator has said it is gone.
    const auto standing = standing_of(nodes);
    std::set<NodeId> members;
    for (const auto& id : standing.members)
      if (!standing.departed.contains(id)) members.insert(id);
    const auto self = nodes.self().id;
    std::map<NodeId, dannan::membership::NodeRecord> active;
    for (auto& record : nodes.active()) active.emplace(record.id, std::move(record));
    auto asking = std::make_shared<Asking>();
    asking->executor = std::move(executor);
    asking->done = std::move(done);
    asking->waiting = members.size() + (members.contains(self) ? 0 : 1);
    look(tenant, [asking, standing](Look own) {
      asking->asked.failed = own.failed;
      asking->asked.answers.own = holding(own, standing);
      asking->asked.record = std::move(own.record);
      asking->one_in();
    });
    for (const auto& id : members) {
      if (id == self) continue;
      const auto at = active.find(id);
      if (at == active.end()) {
        asking->asked.answers.silent.emplace(id, "it is not in the roster now");
        asking->one_in();
        continue;
      }
      routes.call(at->second, tenant_question_type, question, dannan::sched::FrameType::foreground, deadline, strand,
                  guarded([asking, id](Core&, net::CallOutcome outcome) {
                    take(asking->asked.answers, id, outcome);
                    asking->one_in();
                  }));
    }
  }

  static void take(TenantAnswers& answers, const NodeId& id, const net::CallOutcome& outcome) {
    if (!outcome.reply) {
      answers.silent.emplace(id, outcome.failure);
    } else if (const auto refusal = net::refusal_of(*outcome.reply)) {
      answers.silent.emplace(id, refusal->message);
    } else {
      try {
        answers.peers.emplace(id, decode_tenant_holding(outcome.reply->payload));
      } catch (const BadTenant& bad) {
        answers.silent.emplace(id, bad.what());
      }
    }
  }
};

void TenantWitness::add_route(dannan::Routes& routes) {
  net::Registration question;
  question.name = "aonbharr.tenant_question";
  question.lanes = net::Lanes::data;  // an answer waits on the store, which control work never does
  question.frames = net::Frames::not_control;
  routes.add(tenant_question_type, std::move(question));
}

TenantWitness::TenantWitness(dagda::Context& store, const dannan::Nodes& nodes, dannan::Routes& routes, asio::any_io_executor executor,
                             std::chrono::milliseconds deadline)
    : _core(std::make_shared<Core>(store, nodes, routes, std::move(executor), deadline)) {
  routes.bind_deferred(tenant_question_type, [weak = std::weak_ptr<Core>(_core)](const dannan::membership::NodeRecord& peer, dannan::sched::FrameType,
                                                                                 net::Message request, net::Answer& answer) {
    const auto core = weak.lock();
    return core ? core->asked(peer, request, answer) : net::Handled::failed(503, "stopping", "this node is stopping");
  });
}

TenantWitness::~TenantWitness() { stop(); }

void TenantWitness::ask(const std::string& tenant, asio::any_io_executor executor, Done done) {
  if (!is_tenant_id(tenant)) throw BadTenant("tenant question: not a tenant's id");
  asio::post(_core->strand, [weak = std::weak_ptr<Core>(_core), tenant, executor = std::move(executor), done = std::move(done)]() mutable {
    const auto core = weak.lock();
    if (core && !core->stopped) core->ask(tenant, std::move(executor), std::move(done));
  });
}

void TenantWitness::stop() {
  if (_core->stopped.exchange(true)) return;
  _core->routes.unbind(tenant_question_type);
}

}  // namespace aonbharr::names
