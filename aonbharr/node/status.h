//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// What Aonbharr says of itself on its node's Status: the note
// TODO/2026-12-07-namespace-and-entries.md, "Operating". Each function publishes what one part's
// observer was just told, under that part's keys, and keeps nothing; the composition root calls it
// from the observer, so Status changes when the part does and nothing polls.
//
// The keys are fixed, and the text under each is bounded: a tenant or a host is named in a value,
// never in a key, and only the first few are (law 4). Any thread; waits on nothing but the
// surface's own lock.

#include <cstddef>
#include <map>
#include <string>

#include "aonbharr/names/namespace.h"
#include "aonbharr/names/tenant_loader.h"
#include "aonbharr/serve/spool.h"
#include "dannan/status/surface.h"

namespace aonbharr::node {

inline constexpr std::size_t status_named_max = 4;    // refused records, and conflicts, named of each
inline constexpr std::size_t status_text_max = 2048;  // bytes of one value

// `aonbharr.tenants.*`: the loader's state and the snapshot in force, null before the first load,
// when only the loader's own keys are published.
void publish_tenants(dannan::status::Surface& surface, const names::LoaderState& state, const names::Tenants* snapshot);
// Why no tenants are in force, for an administrator: the loader's last failure as it gave it, which
// may name nodes, so it is not for the public.
std::string tenants_not_loaded(const names::LoaderState& state);

// `aonbharr.paths.*`: totals over every tenant followed, and the first that cannot be read.
void publish_paths(dannan::status::Surface& surface, const std::map<std::string, names::SpaceState>& states);

// `aonbharr.uploads.*`: whether the spool takes uploads, by its last attempt to empty itself.
void publish_uploads(dannan::status::Surface& surface, const serve::Spool::Emptied& emptied);

}  // namespace aonbharr::node
