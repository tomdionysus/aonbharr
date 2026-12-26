# Conforming to the cluster design

2026-12-26. What Aonbharr keeps and calls, laid onto the agreed cluster design
(draft 4g: `../dannan/build/cluster-design-draft4g-2026-12-26.md`; the record
of rulings, `../dannan/build/wt-develop/TODO/2026-12-25-cluster-model.md`,
wins where they differ). Section numbers are the design's. Joining two running
clusters was ruled out in round 24.

## What we keep

One domain. Its file bytes are objects, of one class unless Dagda's class
contract gives a reason for two (4.1).

| Data | Kind | Why |
|---|---|---|
| Tenant: what it was made as, one value, and each later change a key of its own, under its random identity | merged, `later_write_wins` | a cut-off node makes and changes a tenant at once (3.7) |
| A tenant's end, and an upload key withdrawn | merged, a key written once and never removed | neither may come back from a node that was cut off |
| Name claim: name to identity | decided, one key | first decided claim holds the name (R16, R20) |
| Host claim: host to identity | decided, one key | a host serves one tenant (R20.2) |
| Path entries, one space a tenant, `aonbharr.paths.<identity>` | merged, `later_write_wins` | a plain upload never waits on a majority (rules 2, 3) |
| File bytes | objects | copies counted by real holders |

No change of ours is over several keys, so nothing here waits for that rule (4.7)
or its model. The claims wait for decided spaces (G5). See "Tenants".

## The calls

| Call | Decided | Behaviour |
|---|---|---|
| PUT, DELETE, plain | no | never refused for another's write; the path-count bound is the node's own guard, and a condition judged on this node's own view may keep it exact |
| PUT, DELETE with If-Match, If-None-Match or If-Unmodified-Since, `*` included | yes | "held as far as a majority had seen"; 501 until Dagda has the call |
| Tenant made, changed, ended | the claims only | done at once on any node, cut off or not; the answer gives the name and each host as "confirmed", "waiting" or "taken by another" |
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

## Tenants

Ruled by the coordinator on 2026-12-26, from the design's 3.7.

- A tenant is its random identity, made with it and never used again
  (`names/tenant_fields.h`). What it was made as is one value, so no node ever sees
  part of a new tenant. Each later change is a key of its own over that: a setting,
  a host, a header by name, an upload key. A change writes only what differs, so
  changes to different fields on two sides of a split are both kept, and the later
  write wins where both changed one. The fallback and its exceptions are one
  field, as neither is right without the other.
- An upload key is known by its verifier, so a new secret under an old id is
  another key. Two made with one id on two sides: the lower verifier stands on
  every node and the operator is told, until that id is changed.
- A tenant with a change here and not what it was made as is still arriving, and one
  with an entry that cannot be read is named: neither is served.
- An upload key withdrawn, and a tenant ended, are marks written once that beat
  any other write, as for administrators.
- The name and each host are claims, decided one by one. The fields say what the
  tenant wants; the claims say what it has. A host is served only once its claim is
  decided for that tenant, so a half-made tenant serves nothing.
- A claim lost to another tenant is shown as "taken by another", asked for again
  when it is free, and given up only by the change that drops it, or by any node once
  the tenant has ended (`names/tenant_claims.h`).
- A renamed tenant keeps its old name until the new one is confirmed, so a rename
  that loses leaves it the name it had. If another tenant asks for the old name it
  is let go at once, or two that swap names would wait on each other for ever
  (`names/tenant_claiming.h`).
- A change of several fields may be seen part way by another node for a moment.
  Each field is valid by itself, and a change sent again finishes it.
- A write is judged by what this node holds, made at once and answered with its
  spread and where each claim stands (`names/tenant_writes.h`). A write whose end
  is not learnt asks for no claim.

The admin API on this, to be built when Dagda's merged and decided spaces can be
bound (until then the daemon keeps its present tenant store and API):

- `id` is the tenant's identity, in lower-case hexadecimal, and never changes; `name`
  is a setting like the others, so a rename is a PUT. `POST` answers 201 with the
  `id` it drew; a name a tenant here has already is 409 `duplicate`.
- A Tenant gains `claims`: its name and each host with `confirmed`, `waiting` or
  `taken by another`. A write is 200 or 201 whatever its claims say, with the
  spread as for an upload.
- The ETag is the SHA-256 of the name and record as this node holds them. A tenant is
  merged, so a change is guarded by `If-Held` with that ETag, which is optional: 412
  `aonbharr.not_held` when this node holds something else. Two cut-off nodes may both
  pass it: changes to different fields are both kept, and of one field the later
  stands. A tag in `If-Match` is 400 `invalid`, naming `If-Held`; `If-Match: *` is
  taken; there is no 428. (Tir Admin's `docs/admin-api.md`, "Changes".)
- `DELETE` ends a tenant. It is new, and its page asks before it does so.
- A tenant that cannot be read whole here is listed as its `id` and why (`unreadable`), never left
  out, and can be ended.
- `busy` and `unavailable` are 503 `busy`, and `unknown` 503 `timed_out`, each with
  Retry-After; `absent` 404, `not_held` 412, `refused` 400.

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

## Administrators

The cluster's own from founding (3.8). A record for each token, in a merged
space of their own, `aonbharr.administrators`: the key is the token's SHA3-256,
which is of 32 random bytes and so an identity already; the value is its
subject, name and scopes. An issuer is a record of the same space, keyed by 16
random bytes (a seeded one's are of the founding's id and its URL), with the root that signs its certificate in the record, as a file
on one node is no use to the others.

A withdrawal always wins over a change made cut off: a right taken away does not
come back. The later write wins every other difference, so a withdrawal is a key
of its own, `withdrawn/<key>`, written once and never removed, and no rule is
asked of Dagda for it. An identity is never given twice: to let someone in again
is a new token (`node/administrators.h`).

- The `member` event with the cause "founded" writes the `admin.tokens` and issuers of
  the node that ran the act there, once (`node/administrators_seed.h`): first the mark
  `seed/judged`, seeding or nothing to seed; then each record that has neither a record
  nor a withdrawal; then the mark `seed/finished`. Nothing is seeded where the old state
  had administrators. A node that joins writes none of its own.
- A credential is asked of the cluster's tokens, then the issuers, then the
  node's own setting. Only the last is a break-glass (`node/break_glass.h`):
  WARN and a report to the cluster on each use.
- The node's own setting grants nothing its copy of the space shows as withdrawn (Tom,
  2026-12-26): a token whose hash is withdrawn; an issuer whose URL a withdrawn record names, or
  whose seeded identity is withdrawn, unless a record that stands names that URL. A node cut off
  honours its setting until the withdrawal reaches it. `still_granted()` in
  `node/administrators_seed.h` is the rule; it is wired with the rest.
- A node that waits has only its own setting, and says nothing of its use.
- A credential the node does not know while its copy of the space is not whole is answered
  503 with a bare message, never 401; the reason is logged (`node/held_administrators.h`).
- Making and withdrawing one is an admin route (`aonbharr:admin`), which is to be
  designed with the page for it. It takes the hash, never the token.

It needs G1 (a space opened with its kind and rule) and D1 (the event).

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
