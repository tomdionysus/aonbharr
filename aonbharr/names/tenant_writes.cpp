//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/names/tenant_writes.h"

#include <algorithm>
#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <set>
#include <utility>
#include <vector>

#include "aonbharr/names/tenant_claims.h"

namespace aonbharr::names {

namespace {

using Outcome = TenantSaved::Outcome;

struct Caller {
  boost::asio::any_io_executor executor;
  std::function<void(TenantSaved)> done;

  void tell(TenantSaved saved) {
    boost::asio::post(executor, [done = std::move(done), saved = std::move(saved)]() mutable { done(std::move(saved)); });
  }
  void tell(Outcome outcome, std::string why) {
    TenantSaved saved;
    saved.outcome = outcome;
    saved.why = std::move(why);
    tell(std::move(saved));
  }
};

// Every claim a tenant wants.
std::vector<std::string> claims_wanted(const TenantIdentity& identity, const NamedTenant& tenant) { return claims_of(identity, tenant, {}).to_take; }

}  // namespace

// Everything but the constants is used on `strand`.
struct TenantWrites::Core : std::enable_shared_from_this<Core> {
  Core(TenantSpace& entries, TenantClaiming& claims, boost::asio::any_io_executor executor, TenantWritesOptions given)
      : space(entries), claiming(claims), strand(boost::asio::make_strand(std::move(executor))), options(given) {}

  TenantSpace& space;
  TenantClaiming& claiming;
  const boost::asio::any_io_executor strand;
  const TenantWritesOptions options;
  std::set<std::string> in_hand;  // an identity or a new tenant's name, as its key: one for each write in hand

  // Reads, and lets `judge` answer the caller or go on to write(). The hold on `hand` ends with the write.
  template <class Judge>
  void begin(std::string hand, Caller caller, Judge judge) {
    boost::asio::post(strand, [self = shared_from_this(), hand = std::move(hand), caller = std::move(caller), judge = std::move(judge)]() mutable {
      if (!self->in_hand.insert(hand).second) return caller.tell(Outcome::busy, "another write of it is in hand");
      auto& core = *self;
      core.space.read(core.options.deadline, core.strand,
                      [self = std::move(self), hand = std::move(hand), caller = std::move(caller), judge = std::move(judge)](EntriesRead read) mutable {
                        if (!read.answered) return self->refuse(hand, caller, Outcome::unavailable, "the tenants could not be read: " + read.why);
                        try {
                          judge(*self, hand, caller, std::move(read.entries));
                        } catch (const BadTenant& bad) {
                          self->refuse(hand, caller, Outcome::refused, bad.what());
                        }
                      });
    });
  }

  void refuse(const std::string& hand, Caller& caller, Outcome outcome, std::string why) {
    in_hand.erase(hand);
    caller.tell(outcome, std::move(why));
  }

  // The tenant to change or end; none when the caller was told why not.
  std::optional<NamedTenant> held(const std::string& hand, Caller& caller, const TenantIdentity& identity, const TenantEntries& entries) {
    auto here = tenants_of(entries);
    if (const auto found = here.tenants.find(identity); found != here.tenants.end()) return std::move(found->second);
    if (here.unreadable.contains(identity))
      refuse(hand, caller, Outcome::refused, "an entry of the tenant cannot be read");
    else if (here.arriving.contains(identity))
      refuse(hand, caller, Outcome::unavailable, "the tenant is still arriving here");
    else
      refuse(hand, caller, Outcome::absent, "there is no such tenant");
    return std::nullopt;
  }

  // `was` is the tenant before, none for a new one.
  void write(std::string hand, Caller caller, const TenantIdentity& identity, const std::optional<NamedTenant>& was, TenantEntries entries,
             TenantEntries differing) {
    auto dropped = was ? claims_wanted(identity, *was) : std::vector<std::string>();
    if (differing.empty()) return settle(hand, std::move(caller), identity, std::move(dropped), entries, EntriesWritten{true});
    for (const auto& [key, value] : differing) entries.insert_or_assign(key, value);
    space.write(std::move(differing), options.deadline, strand,
                [self = shared_from_this(), hand = std::move(hand), caller = std::move(caller), identity, dropped = std::move(dropped),
                 entries = std::move(entries)](EntriesWritten written) mutable {
                  if (!written.written) return self->refuse(hand, caller, Outcome::unknown, "the write is not known to be made: " + written.why);
                  self->settle(hand, std::move(caller), identity, std::move(dropped), entries, written);
                });
  }

  // The write is made, so the tenant is free for the next; the caller waits for its claims.
  void settle(const std::string& hand, Caller caller, const TenantIdentity& identity, std::vector<std::string> dropped, const TenantEntries& entries,
              const EntriesWritten& written) {
    in_hand.erase(hand);
    auto here = tenants_of(entries);
    TenantSaved saved;
    saved.outcome = Outcome::made;
    saved.identity = identity;
    saved.held = written.held;
    saved.sought = written.sought;
    const auto asked_for = claims_others_want(identity, here.tenants);
    if (const auto now = here.tenants.find(identity); now != here.tenants.end()) saved.tenant = std::move(now->second);
    const auto wanted = saved.tenant;
    claiming.settle(identity, wanted, dropped, asked_for, strand, [caller = std::move(caller), saved = std::move(saved)](ClaimsSettled claims) mutable {
      saved.claims = std::move(claims);
      caller.tell(std::move(saved));
    });
  }
};

TenantWrites::TenantWrites(TenantSpace& space, TenantClaiming& claiming, boost::asio::any_io_executor executor, TenantWritesOptions options)
    : _core(std::make_shared<Core>(space, claiming, std::move(executor), options)) {}

void TenantWrites::add(const TenantIdentity& identity, NamedTenant wanted, boost::asio::any_io_executor executor, std::function<void(TenantSaved)> done) {
  auto hand = name_key(wanted.name);
  _core->begin(std::move(hand), Caller{std::move(executor), std::move(done)},
               [identity, wanted = std::move(wanted)](Core& core, const std::string& hand, Caller& caller, TenantEntries entries) {
                 const auto here = tenants_of(entries);
                 if (here.ended.contains(identity)) return core.refuse(hand, caller, Outcome::absent, "the tenant has ended");
                 if (here.tenants.contains(identity) || here.unreadable.contains(identity) || here.arriving.contains(identity)) {
                   const auto was = core.held(hand, caller, identity, entries);
                   if (was) core.write(hand, std::move(caller), identity, was, std::move(entries), {});
                   return;
                 }
                 const auto same = std::find_if(here.tenants.begin(), here.tenants.end(), [&](const auto& one) { return one.second.name == wanted.name; });
                 if (same != here.tenants.end()) {
                   core.in_hand.erase(hand);
                   TenantSaved saved;
                   saved.outcome = Outcome::duplicate;
                   saved.identity = same->first;
                   saved.tenant = same->second;
                   saved.why = "a tenant has that name";
                   return caller.tell(std::move(saved));
                 }
                 auto made = make_tenant(identity, wanted);
                 core.write(hand, std::move(caller), identity, std::nullopt, std::move(entries), std::move(made));
               });
}

void TenantWrites::change(const TenantIdentity& identity, Change change, boost::asio::any_io_executor executor, std::function<void(TenantSaved)> done) {
  _core->begin(identity_text(identity), Caller{std::move(executor), std::move(done)},
               [identity, change = std::move(change)](Core& core, const std::string& hand, Caller& caller, TenantEntries entries) {
                 const auto was = core.held(hand, caller, identity, entries);
                 if (!was) return;
                 const auto wanted = change(*was);
                 if (!wanted) return core.refuse(hand, caller, Outcome::not_held, "the tenant is not the one read");
                 auto differing = change_tenant(identity, entries, *wanted);
                 core.write(hand, std::move(caller), identity, was, std::move(entries), std::move(differing));
               });
}

void TenantWrites::end(const TenantIdentity& identity, boost::asio::any_io_executor executor, std::function<void(TenantSaved)> done) {
  _core->begin(identity_text(identity), Caller{std::move(executor), std::move(done)},
               [identity](Core& core, const std::string& hand, Caller& caller, TenantEntries entries) {
                 const auto here = tenants_of(entries);
                 std::optional<NamedTenant> was;
                 if (const auto found = here.tenants.find(identity); found != here.tenants.end())
                   was = found->second;
                 else if (!here.unreadable.contains(identity) && !here.arriving.contains(identity))
                   return core.refuse(hand, caller, Outcome::absent, "there is no such tenant");
                 core.write(hand, std::move(caller), identity, was, std::move(entries), end_tenant(identity));
               });
}

}  // namespace aonbharr::names
