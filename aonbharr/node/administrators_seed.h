//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// The first administrators of a cluster, taken once from the settings of the node that ran its founding act
// (the cluster design, 3.8). They go into the space of node/administrators.h in three steps, each held
// before the next: whether there is anything to seed, the records, and that the seed is finished. A run cut
// short goes on from what the space holds; a finished one is never begun again, so an administrator taken
// away does not come back from a file that still names it.
//
// Only that node seeds of itself; in the other cases 3.8 names, an operator starts it. Which it is, is the
// caller's to know.

#include <map>
#include <string>
#include <vector>

#include "aonbharr/node/administrators.h"
#include "dannan/crypto/ports.h"

namespace aonbharr::node {

struct AdministratorsSeed {
  std::vector<dannan::admin::Token> tokens;
  std::vector<TrustedIssuer> issuers;
};

// What the copies of every node the founding names say of an administrators' space before it.
enum class EarlierAdministrators {
  none,      // each copy was read, or is known to hold none
  held,      // one holds a record, a withdrawal or a mark: its administrators stand, and nothing is seeded
  not_known  // one could not be read
};

struct SeedStep {
  std::map<std::string, dannan::net::Bytes> writes;  // to be held before the next step is asked for
  bool finished = false;
  std::string waits;  // why there is nothing to write yet, for the operator
};

// An issuer's identity comes from the founding and its URL, never its place in the settings, so a file edited
// between two runs does not give one identity to two issuers. A token's is its hash as ever. `founding` is
// the founding's id; without one BadAdministrator.
IssuerIdentity seeded_issuer(const std::string& founding, const std::string& url, const dannan::crypto::Hash& hash);

// The next step, from this node's copy of the space. A record is written only where its identity has neither
// a record nor a withdrawal. A seed that cannot be written whole throws BadAdministrator before any of it is.
SeedStep next_seed_step(const std::map<std::string, dannan::net::Bytes>& entries, const AdministratorsSeed& seed, const std::string& founding,
                        EarlierAdministrators earlier, const dannan::crypto::Hash& hash);

// What of a node's own setting may still let someone in, by its copy of the space (Tom, 2026-12-26: "Removal
// stops it"): all but a token withdrawn, and an issuer whose seeded identity is withdrawn or whose URL a
// withdrawn record names, unless a record that stands names that URL, as when it was added again. Nothing
// is withdrawn that this copy does not show yet. `founding` is empty on a node that waits.
AdministratorsSeed still_granted(AdministratorsSeed setting, const std::map<std::string, dannan::net::Bytes>& entries, const std::string& founding,
                                 const dannan::crypto::Hash& hash);

}  // namespace aonbharr::node
