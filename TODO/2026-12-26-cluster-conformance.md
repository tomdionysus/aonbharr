# Conforming to the cluster design

2026-12-26. What Aonbharr keeps and calls, laid onto the agreed cluster design
(draft 4f: `../dannan/build/cluster-design-draft4f-2026-12-26.md`; the record
of rulings, `../dannan/build/wt-develop/TODO/2026-12-25-cluster-model.md`,
wins where they differ). Section numbers are the design's. Joining two running
clusters was ruled out in round 24.

## What we keep

One domain. Its file bytes are objects, of one class unless Dagda's class
contract gives a reason for two (4.1).

| Data | Kind | Why |
|---|---|---|
| Tenant record, keyed by the tenant's random identity | decided | a tenant is one agreed thing |
| Name key: name to identity | decided | first decided claim holds the name (R16, R20) |
| Host claim: host to identity | decided | a host serves one tenant (R20.2) |
| Path entries, one space a tenant, `aonbharr.paths.<identity>` | merged, `later_write_wins` | a plain upload never waits on a majority (rules 2, 3) |
| File bytes | objects | copies counted by real holders |

The record, the name key and the host claims change together, so making or
changing a tenant is a change over several keys of one space. That rule (4.7) is not
built until its model passes: we write it against a fake and ship none of it.
It is not split into single-key changes, which would show a half-made tenant.

## The calls

| Call | Decided | Behaviour |
|---|---|---|
| PUT, DELETE, plain | no | never refused for another's write; the path-count bound is the node's own guard, and a condition judged on this node's own view may keep it exact |
| PUT, DELETE with If-Match, If-None-Match or If-Unmodified-Since, `*` included | yes | "held as far as a majority had seen"; 501 until Dagda has the call |
| Tenant made, changed, ended | yes | a cut-off node may make one: the identity at once, the name unconfirmed until decided |
| GET, HEAD, listings | no | from what the node holds, cut off, waiting or arriving |

An upload is acknowledged when as many real holders as its level asks for have it.
Levels: `replicated` (default), `durable`, and `persisted`, the one-node level. Short of
the level the answer is 503, "not confirmed", with the number that hold it: the write
is kept and may take effect. A retry keeps the first try's stamp.

What a read says:

| The store says | We answer |
|---|---|
| held here or fetched | the file |
| no such path, and the space has caught up | 404 |
| no such path, and it has not | 503 with Retry-After |
| `copies_unreachable` | 503 with Retry-After |
| `named_and_gone` | 500, logged, and listed for the operator |

The reads of objects are behind a port of ours (`serve/object_reads.h`), whose adapter
gives `named_and_gone` once Dagda does (G3).

## Names

- An exact host name wins at once over a wildcard (R21.2).
- Two cut-off members may each take one host name or tenant name. The first claim
  decided serves; the other tenant is kept whole under a marked name and the
  operator is told. Today a host claimed twice is served by neither
  (`names/route.h`): that goes.

## Late data

Kept by Dagda until we answer (4.9). A late path nobody has changed since is
taken; one that differs is listed for the operator. A late path whose bytes
are gone is never put over one that serves. An entry nobody answers is
settled by an operator, never by its age.

## Founding

The daemon founds nothing and has no setting for it. The operator runs Dannan's
act once, on one node (4.4, 4.9). Until then the operations listener says
"waiting, not founded"; a node with old stores serves what it holds. Over
existing stores the act names the path spaces' kind and rule. Tests of one node
run the act too. `admin.tokens` and the issuers become a seed at founding and
then a break-glass, logged WARN on each use.

## What goes

- The refusal of a plain put that others keep racing (`names/namespace.cpp`): its last
  try carries no condition. The settle of a put made again goes when Dagda can
  retry with the first try's stamp (G2); until then it keeps a late retry from
  undoing another's write.
- The every-member check and the lease on tenant changes
  (`names/tenant_intake.cpp`).
- Stand-down by hand on every node (`node/stand_down.*`, the `aonbharrd` command):
  `leaving` and `retired` take its place.
- A first read treated as a failure because a member did not answer
  (`names/tenant_loader.cpp`, `names/namespace.cpp`).
- `keep_both` for tenant records (`names/adopt.h` on `feature/keep-both`).

## Our limits beside the reference's

nginx has no equivalent of a tenant change or a name claimed twice. A conditional upload
refused while cut off (503) has none either: a single server is always its own
majority, as a cluster of one is here.

## What we wait for

From Dannan: D1 node states and events; D2 the founding tools; D3 `leaving`,
`retired` and the delay; D4 reachability and addresses.

From Dagda: G1 kind and rule at open; G2 a put's real holders and a retry with
its first stamp; G3 the object read's distinct answers; G4 `arrived` and
`caught_up` for each space; G5 decided changes, over several keys; G6 a decided change of one key
in a merged space, its mark above the value judged; G7 the hand-over; G8 object
classes.

## The headers

Declared on 2026-12-26 for hosts to write ports and fakes against, served by
nothing yet: Dannan's contract 2 (`feature/contract-2`, `dannan/cluster/`) and
Dagda's version 10 (`feature/cluster-contract`, `dagda/context_v10.h`).

| Need | Declared as |
|---|---|
| D1 | `Cluster::states`, `set_state`, `subscribe` |
| D2 | `Operator::found_here`, `found_again` (`SpaceRule` names a space's kind) |
| D3 | `Cluster::leave`, `delay_retired`; `NodeState::leaving`, `retired` |
| D4 | `Cluster::reach` |
| G2, objects | `ClassedObjects::write`, `SpreadEvidence::holders` |
| G3 | `ObjectRead::absence` |
| G4 | `SetState::arrived`, `caught_up` |
| G7 | `LateDataPort` |
| G8 | `ObjectClass` |
| G1, G5, G6 | not yet |
| G2, path entries | not yet: the holders of a merged write, and a retry with its first stamp |

- `persisted` is `WriteLevel::one_node`; the other two levels are `spread`. We judge
  a level met by the holders named, never by the spread the class seeks.
- A plain "not found" for an object is final: every member answered and none
  holds it. For us a path names it, so it is answered as `named_and_gone`.
- A conditional change is on the place a read gave (`Expect::at_is`), not on a count.
