//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "aonbharr/node/status.h"

#include <algorithm>
#include <cstdint>
#include <string_view>

namespace aonbharr::node {
namespace {

constexpr std::size_t part_max = 253;  // a host is named whole; a refused key is cut to it
constexpr std::size_t refused_why_max = 240;
constexpr std::size_t conflict_tenants_max = 2;  // tenants named of one host

// At most `max` bytes of `in`, each that is not printable ASCII as `?`: a refused key is whatever
// the space held, and a reason may quote one.
std::string shown(std::string_view in, std::size_t max) {
  std::string out(in.substr(0, max));
  for (char& c : out)
    if (c < 0x20 || c > 0x7e) c = '?';
  return out;
}

std::string and_more(std::size_t all, std::size_t named, const char* before) {
  return all > named ? before + ("and " + std::to_string(all - named) + " more") : std::string();
}

const char* text_of(names::LoaderPhase phase) {
  switch (phase) {
    case names::LoaderPhase::stopped:
      return "stopped";
    case names::LoaderPhase::opening:
      return "opening";
    case names::LoaderPhase::loading:
      return "loading";
    case names::LoaderPhase::loaded:
      return "loaded";
    case names::LoaderPhase::retrying:
      return "retrying";
    case names::LoaderPhase::over_bound:
      return "over_bound";
  }
  return "unknown";
}

// The first status_named_max of `all`, each as `say` puts it, then how many are left.
template <class T, class Say>
std::string first_of(const std::vector<T>& all, Say say) {
  const auto named = std::min(all.size(), status_named_max);
  std::string out;
  for (std::size_t i = 0; i < named; ++i) out += (i == 0 ? "" : "; ") + say(all[i]);
  return out + and_more(all.size(), named, "; ");
}

std::string say_refused(const names::RefusedTenant& refused) { return shown(refused.key, part_max) + ": " + shown(refused.why, refused_why_max); }

std::string say_unsettled(const names::UnsettledTenant& tenant) {
  return shown(tenant.id, names::label_max_bytes) + ": " + std::to_string(tenant.records) + " records";
}

std::string say_conflict(const names::HostConflict& conflict) {
  const auto named = std::min(conflict.tenants.size(), conflict_tenants_max);
  std::string out = shown(conflict.host, part_max) + " claimed by ";
  for (std::size_t i = 0; i < named; ++i) out += (i == 0 ? "" : ", ") + shown(conflict.tenants[i], names::label_max_bytes);
  return out + and_more(conflict.tenants.size(), named, ", ");
}

}  // namespace

void publish_tenants(dannan::status::Surface& surface, const names::LoaderState& state, const names::Tenants* snapshot) {
  surface.publish("aonbharr.tenants.phase", std::string(text_of(state.phase)));
  surface.publish("aonbharr.tenants.failures", static_cast<std::uint64_t>(state.failures));
  surface.publish("aonbharr.tenants.why", shown(state.why, status_text_max));
  if (snapshot == nullptr) return;
  const auto& conflicts = snapshot->hosts.conflicts();
  surface.publish("aonbharr.tenants.generation", static_cast<std::uint64_t>(snapshot->at.generation));
  surface.publish("aonbharr.tenants.loaded", static_cast<std::uint64_t>(snapshot->records.size()));
  surface.publish("aonbharr.tenants.refused", static_cast<std::uint64_t>(snapshot->refused.size()));
  surface.publish("aonbharr.tenants.refused_first", first_of(snapshot->refused, say_refused));
  surface.publish("aonbharr.tenants.unsettled", static_cast<std::uint64_t>(snapshot->unsettled.size()));
  surface.publish("aonbharr.tenants.unsettled_first", first_of(snapshot->unsettled, say_unsettled));
  surface.publish("aonbharr.tenants.conflicts", static_cast<std::uint64_t>(conflicts.size()));
  surface.publish("aonbharr.tenants.conflicts_first", first_of(conflicts, say_conflict));
}

void publish_paths(dannan::status::Surface& surface, const std::map<std::string, names::SpaceState>& states) {
  std::uint64_t readable = 0;
  std::uint64_t writable = 0;
  std::uint64_t retrying = 0;
  std::uint64_t entries = 0;
  std::string first;
  for (const auto& [tenant, state] : states) {
    if (state.readable) ++readable;
    if (state.writable) ++writable;
    if (state.phase == names::SpacePhase::retrying) ++retrying;
    entries += state.entries;
    if (!state.readable && first.empty()) {
      first = shown(tenant, names::label_max_bytes);
      first += ": " + (state.why.empty() ? std::string("not opened yet") : shown(state.why, status_text_max - first.size() - 2));
    }
  }
  surface.publish("aonbharr.paths.tenants", static_cast<std::uint64_t>(states.size()));
  surface.publish("aonbharr.paths.readable", readable);
  surface.publish("aonbharr.paths.writable", writable);
  surface.publish("aonbharr.paths.retrying", retrying);
  surface.publish("aonbharr.paths.entries", entries);
  surface.publish("aonbharr.paths.unreadable_first", first);
}

void publish_uploads(dannan::status::Surface& surface, const serve::Spool::Emptied& emptied) {
  const bool taken = emptied.end == serve::SpoolEnd::done;
  surface.publish("aonbharr.uploads.taken", taken);
  surface.publish("aonbharr.uploads.why", taken ? std::string() : shown(emptied.why, status_text_max));
}

}  // namespace aonbharr::node
