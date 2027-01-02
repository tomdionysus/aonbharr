# Aonbharr - Active Work

Last updated: 2026-12-26. `COMPLETED.md` is the record. The history was
rewritten on 2026-12-14 to Tom's address (`COMPLETED.md`); commit ids here
are the new ones, and `build/before-author-fix.bundle` keeps the old. The specification
is [`2026-12-06-spec.md`](2026-12-06-spec.md); the asks of the other
projects are [`2026-12-06-requests.md`](2026-12-06-requests.md).

## Resume here

Resumed 2027-01-01 (Tom, directly: the stand-down is lifted). The coordinator changed the
order (2027-01-01); those rulings are under Decisions. The history rewrite and the run on it
are done (`COMPLETED.md`). In this order:

1. The intake scene on `TenantWrites` (`feature/cluster-model`): never made without saying how many
   hold it. Found by reading: a write that finds nothing to change (an add asked again after an
   `unknown`, a change already so) answered `made` with held 0 of 0, which `Spread::is_short()` gives
   as whole. The coordinator ruled (2027-01-01, option A, no stopgap): `TenantSpace::holders()` asks
   how many members hold the tenant's entries as this node does, or later, without writing or
   stamping; answered, `made` with those counts and `already`; not answered, `unknown` and no claim
   asked. The operator's line says "so already" with the count. Red at `8498282` (the port, the
   fake's `lands_unknown` and `unheld`, three `NamesTenantWrites` and two `NamesTenantFiles` cases;
   5 red, 24 green), green at `4faf3dd` (29 of 29 by name, the suite once 596 of 596, two disabled),
   merged as `c4776b8`. The coordinator ruled: the intake's disabled case stays until the intake
   goes with the adapters, naming its replacement (`8730098`); for several keys `held` counts the
   members that hold all of them, answered per member, and `sought` is at least 1 (`78e64c1`, comments
   only; merged as `a403215`). Dannan's floor of 1 of sought stays different by ruling: our `made`
   starts claims, its change starts nothing. Dagda has the real question (G2, without a
   new stamp), which blocks the adapter only, and answers after its 0.9.0 suite.
2. The administrators' admin route is done on `feature/cluster-model` and accepted by the
   coordinator (2027-01-01): the statuses as ruled (`68d7c18`), the routes described in
   `admin/openapi.json` (`9f8fc73`, the suite once 591 of 591, two disabled as before), and the key
   named SHA3-256 there (`f398f01` red, `8f06795`, 68 of 68 by name; the suite's result stands, as
   the coordinator ruled). It stays off the real space until Dagda's G1. Two cases wait for Lugh's
   verifier release (an issuer withdrawn is refused at the next request; a call checked against
   either of two roots of one URL). Merged to `develop` as `af58dd8` (Tom, 2027-01-01).
   The dashboard (`feature/if-held`, 2027-01-01) is pinned to Tir Admin UI Library 0.1.8 (`0775d02`),
   its gate once on it: tsc, 47 of 47, both builds. Its two owed breaks each failed once alone: "ends a
   tenant for good" (an identity drawn twice; run on the library's 26 December head, 0.1.7 by its
   number) and "says a change is saved, and how many nodes hold it" (no spread in body or header, on
   0.1.8: past "Saved", red at `/1 of (the )?3/`). A header-only break had left it green, rightly:
   the library reads the body first. The branch is not merged: its C++ waits for `Call::if_held`.
3. blackraven.co.nz: the one-page plan (`build/live/blackraven-plan.md`, private) is accepted by the
   coordinator as the draft, with its five changes made. Nothing live before the tags of Dannan 0.16.0
   and Dagda 0.9.0, our gate on them, and Tom's yes to each step; the site stays on CloudFront
   meanwhile. The coordinator holds Tom's four choices (X25519 beside the hybrid on this name, www as
   a redirect, the DNS changes, the replicas) until the tags are near. The read-only IPv6 look goes
   with the first install's look at each node, not before.
4. If-Held, last and not waited on: on Dannan 0.16.0 once out, or on Lir's prefix if Lir opens
   first. Run once as written, with no break. Tir Admin UI Library 0.1.8 is tagged.

Push to GitHub only: the forge is decommissioned (Tom, 2026-12-27). Before each push, the
branch's files and its unpushed subjects are checked for the code-query tool's name, machine
names and private addresses.

What is written, and what it stands on:

2026-12-26. The stop of 2026-12-25 on all development is lifted (Tom, relayed
by the coordinator, 14:41Z): "the focus is on building out and integrating
with the new Dannan/Dagda structure. All Tir projects must conform to it ASAP."
Questions go to the coordinator, who puts them to Tom. Aonbharr has no
objection to the cluster design, draft 4g (entries up to 134). How we conform, and what we wait
for from each project, is
[`2026-12-26-cluster-conformance.md`](2026-12-26-cluster-conformance.md).

In order:

1. The conformance work, on `feature/cluster-model` (off `feature/admin-kit`,
   worktree `build/model-tree`). Committed there, each piece apart and wired to nothing
   where it says so (`COMPLETED.md`, 2026-12-26): a plain PUT never refused for others'
   writes; a file nobody holds any more is a 500 (`serve/object_reads.h`; Dagda's
   adapter cannot say it before G3); `node/standing.h`; `node/break_glass.h`;
   `node/administrators.h`; tenants as merged fields with decided claims
   (`names/tenant_fields.*`, `tenant_claims.*`, `tenant_claiming.*`,
   `HostTable::of_claims`).

   Also committed there: the operator's files over `TenantWrites`, an upload's short spread
   and the one-node level, each run red and green (`COMPLETED.md`). One case stays red, never
   weakened, until Dagda acknowledges a path's commit on `held` (G2):
   `ServeUploads.ATenantOfTheOneNodeLevelIsAnsweredByAMemberAlone`.

   Not compiled yet; item 1 above builds it. No commit after `abe6648` has been seen green:
   - the rule for claims (`names/claim_record.*`) and their settling by any node
     (`names/tenant_space.h`, `tenant_claiming.*`);
   - `names/claim_keeper.*`, which settles every claim after a wake (the tenants, the claims or
     the members within reach changed) and again by the retry policy while something is undone;
   - `names/claim_release.*`, the operator's act for a claim whose asking was lost. It goes onto
     Dannan's operator route, behind its check of the node's key, with step 7;
   - `node/administrators_seed.*`, the seed of the administrators, in three steps each held before
     the next. Nothing calls it before Dannan's `member` event (step 7);
   - `node/held_administrators.*`, which answers 503 and never 401 for a credential this node does
     not know while its copy of the administrators is not whole. Wired with step 7;
   - `TenantClaiming::look`, by which a GET says where each claim stands and decides nothing;
   - `still_granted()` (`node/administrators_seed.*`), by which a node's setting grants nothing the
     cluster's data shows as removed; the composition root makes the break-glass of what it leaves,
     again at each change of the space (step 7);
   - the smoke test's list of fuzz targets, which two new targets had made red.
   Committed too: the dashboard's part of the one-node level, its gate green (`COMPLETED.md`).
2. The tenant admin API over `TenantWrites` is written (`serve/tenant_api.*`, `1fcf32c`, `7e72c6b`;
   the note, "Tenants"), a class of its own beside the present one, which the daemon keeps until
   the adapters exist. It and what it stands on are committed and not compiled: the tenant's JSON,
   a whole list's page and the short spread's words, shared with `serve/admin_api.cpp` and
   `uploads.cpp`; `unseen`, `identity_named()` and the guard on `TenantWrites::end` (`3e50528`).
   Next, in order:
   - `If-Held` is written on `feature/if-held` (`51fb3b2`, off `feature/cluster-model`, worktree
     `build/if-held-tree`, local, not compiled) by the kit's own `Call::if_held`. That is on
     Dannan's `develop` (`d422d63c`) and in none of the prefixes we build on, so it is built and
     run on Lir's private prefix of that `develop` with Dagda's repin (`b0e62f15`, `6c77b6dac`),
     read only, or on Dannan 0.16.0, whichever comes first (item 5 above). Below that `develop`
     the API ignores the field;
   - on the same branch, as they change with the swap and not before it: the document
     (`aonbharr/admin/openapi.json`), the dashboard's client (`app/api.ts`) and its stand-in
     (`standin/standin.ts`: options `spread`, `waiting`, `unreadable`, and `acme_id`) are written.
     So are the screens and both test files, run red and green (`COMPLETED.md`), and
     `ServeTenantApi.TheDocumentDescribesEveryAnswer` with its fixture
     (`test/fixtures/described.h`), not compiled, whose red is owed. `ServeAdminApi` checks the
     document against the present routes, so it is red there until the swap;
   - the port's mapping onto Dagda's header revision 3 (`1f0584be5`, `stands_now`).
   With the adapters: `add-tenant` and `set-tenant` write the new files, the admin API goes onto
   `TenantWrites`, and `names/tenant_intake.*`, `tenant_witness.*` and `TenantChange::base` go.
   Settled for the API while reading (the note, "Tenants", holds the rest):
   - a POST takes no `Change-Id`: the web standard asks it of high-rate user data only, and an add
     sent twice is refused by its name, 409;
   - `claims` is `{"name": <state>, "hosts": {<host>: <state>}}`; a tenant's list has `name` as a
     field to sort, filter and search on, by a shape of its own (`named_tenant_list()`);
   - a tenant with an entry that cannot be read, or still arriving, is not left out: the list and
     a GET answer `{"id", "unreadable"}`, as the paths' list does, with no ETag. The text says how
     many entries, never their keys, as an upload key's entry is named by its verifier;
   - `DELETE` takes such a tenant too, or it would stay for ever; with `If-Held` it is 412, as no
     tag can match;
   - a PUT carries the tenant's upload keys over, as its body never names them;
   - the ETag is over the name, then the record's encoding, whose first byte no name can hold.
3. Left for Dannan's step 7: a member still arriving, with part of a space, answers 503
   and not 404 for a path it does not find, by `SetState::caught_up`; the standing is
   fed by `Cluster::states`; the administrators' seed takes Dannan's `member` event. A
   member that is cut off serves what it holds already, with no change of ours.
4. Remove what the design replaces (the note, "What goes").

One case is red on the trial's prefix and green on the second pair:
`NamesTenantIntakeOfThree.AnAddIsNotSaidToBeMadeAfterASplitBeforeItsWrite`. The commit
is answered short of its majority, standing on this node, and the intake words every
unfinished commit as a write that failed, where the case wants "not known". The file is
kept and tried again, and nothing is said to be made. The mend is the
`short_of_majority` item below; the code is replaced by item 2. It stays red until then.

Draft 4g is answered "no objection": its text of 6cbc000e, and on 2026-12-26 its entries
89 to 114 (`bfea9e73`), which ask no change of ours, 115 to 119 (`cbe832b1`), with one
condition on 115 (below, "Claims on names given up"), now its entry 120, and 120 to 125
(`19a0ca64`), 126 and 127 (`bd7fcb47`), 128 to 131 (`f3dba9e4`) and 132 to 134 (`dac72932`). A
hash of a random secret is a random id (3.8), so our tokens keep their hash as identity when
seeded too (Dannan agrees). Our administrators have been in each node's settings and in no store,
so nothing of an old cluster's is carried over (132). A brought claim is answered from the
tenants' entries, whatever order it comes in (134).
`name_unconfirmed` is the fixed name of that mark wherever it is printed as data. An end of a wait after the change was sent
is `timed_out`, not known made; `cancelled` means nothing was sent (112). `caught_up` counts
the node itself, so a cluster of one is caught up (99). We do not use the kit's `UserStore`:
people sign in through Lugh, and our administrators are token hashes in a space of our own. A write
short of its spread, and the guard `If-Held` on merged objects, are in Tir Admin's
`docs/admin-api.md`, "Changes". The path entry's own spread, and so DELETE's, waits for
Dagda's step 6, as does the merged register's. A cluster of one is not short for ever, as
the count sought is bounded by the members that may hold the class. Dagda's second header
revision adds `ClassedWrite::spread` and `SpreadEvidence::members`.

The flood of log lines from a cluster not yet founded is mended on Dannan's `develop` ("Say why a
node waits once, not at every try"), and `If-Held` on merged objects landed beside it; both
reach us with 0.16.0.

Changes over several keys or sets are not to be built until 4.7's model passes (Dannan's hold,
2026-12-26). Nothing of ours is one, so nothing waits for it.

Dannan's and Dagda's first headers are out (the note, "The headers"): our ports
and fakes are written against them now. Hosts move onto the real thing when
Dannan's contract 2 works (its step 7).

Answered on 2026-12-26: feature branches, designs included, may be committed and
pushed (Tom). Merges to `develop` since 2027-01-01: see Decisions, "Green feature work merges";
the trial stops (Tom; done); tenants are merged fields and single-key claims, which
replaces "the tenant commit waits for the model" (the coordinator). The cluster
design's first releases are Dannan 0.16.0 and Dagda 0.9.0 (Tom, 16:00Z; Dannan's
confirmation, relayed): our merge and our first install both wait for them. The
kit items planned for 0.17.0 are in 0.16.0, the admin routing and page base first.
Nothing is installed on a live node before the new releases.

## Standing facts behind the work

Where one differs from the section above or the conformance note, those win.

**After the console trial** (ended 2026-12-26, `COMPLETED.md`), red first:

- an upload with no `Content-Type` takes its type from the file's extension by
  a table, the operator's to change (`serve/uploads.cpp`), as nginx does;
- the ETag changes with the media type, before conditionals are bound (RFC 9110
  8.8.1: today it is the content's hash alone);
- the admin page's four gaps (Decisions, "The shape of the admin interface"),
  on the library's tag with the shared host and on Dannan 0.16.0. "You" showing
  the subject twice is the library's; Tir Admin is told.

**Branches.** `develop` waits for Dagda 0.9.0 on Dannan 0.16.0, both tagged, which
carry the cluster design. Conforming to the design reshapes what merges.

| Branch | State |
|---|---|
| `feature/listeners` | 399 of 399 on `build-dev/prefix/usr`; the classical certificate settings remain |
| `feature/register-majority` | 414 of 416, off `feature/listeners` |
| `feature/keep-both` | 438 of 440, then the two mended and the intake's 53 of 53; worktree `build/keep-both-tree`; `set-tenant` with hosts was to merge only with it; its rule for tenant records is replaced, its `later_write_wins` for paths stands |
| `feature/admin-kit` | 432 of 434 on 2026-12-24, off `feature/register-majority`; only named cases since |
| `feature/cluster-model` | off `feature/admin-kit`, pushed; named cases only |

- The two red, never weakened, wait for Dagda 0.9.0:
  `AMemberThatNoLongerSeesItsPeersStillCommitsNothing` and the last line of
  `AMemberRestartedAloneReadsWhatItHoldsAndCommitsNothing`. P3.3 and the public
  text say so in a sentence, to be taken out then.
- The dashboard, its CI job, its packaging and the daemon's serving of it
  (`admin.web`, `read_console_module`) stay out of the merge, on a branch of
  their own, until the library's checks are green. The admin API may merge.
- The whole suite runs once on the tagged pins before any merge.

**On Dagda's repin** (`feature/dannan-0160`, `6c77b6dac`; it posts the shared
prefix on the claim board): build `feature/admin-kit` there once, with
`-Werror=return-type`, to prove `test/fixtures/on_world.h` on
`contract::Cancel`. It lacks `88cefefc3` and `5f0d17deb`: read a red in the
loader's cases against those first.

**On Dagda 0.9.0 and Dannan 0.16.0, tagged** (written before they took on the
cluster design; check each against their change logs first):

- the loader and the witness take the view of a short read when there is one;
  the loader's reason names the away member from the read's structured evidence,
  never its text; `form_not_read` is a write not made;
- a path's commit and a DELETE are acknowledged on the copies held;
- Lugh's client at `902ce5f` or later: the root gives it its logger
  (`trusted.keys.logger.emplace(...)`, scope `aonbharr.issuers`), and the test of
  an issuer out of reach asks for the warning that names it;
- 503 `short_of_majority` with `held`, `needed`, `members` for a tenant's write
  known to be held; `timed_out` also where it is not known to be made;
- the fixture gives way to `World::schedule_cancel`; `http.header_bytes` takes
  its default; the public helper that logs what escapes `io.run()`; every
  switch over `agree::Unanswered` (`refused` is new), and no blind retry of an
  unknown set; CORS, `ServeOptions::always` and `evaluate` as D1 to D3 bind;
- one-way, and a whole-cluster restart (wire 4, wrap/2). 0.10.0 is a second
  one-way move, with `register_migration_consumer` and `migration_done` for our spaces;
- then the full gate (release and one `-fsigned-char` run), `ci.sh check`,
  `LLMS.yaml` rationalised, the merge, and merged branches removed from both
  remotes (`/Users/me/devroot/lir-develop-cluster/build/branches-order.md`).
  The dashboard job's first hosted run is read once and reported.

**The first install** (the four live nodes, by hand: Decisions) waits for Dannan
0.16.0, Dagda 0.9.0, the library, a compliant dashboard and our full
gate, then the coordinator's go-ahead on the day. The plan, private in
`build/live/install-plan.md`, is to be redone on the design. Owed before it, on
build nodes and the tagged set: the unit's first start; four real members and
their memory under the site's upload, which sets `cluster.memory_bytes`; the
cluster port forwarded at each site, by Tom. The plan's rules: read-only checks
first, one node at a time, an armed way back, a board note before each, no reboot,
nothing that restarts Mimir, packages by name and version and simulated first,
the four alike, loopback ports read with `ss -ltn` then. `storage.data.replicas`
is 4 there; we recommend 3, and Tom has not answered. The site's exact
Content-Security-Policy comes from Tir Admin's plan once Tom has agreed it. Its other
settings: fallback `/index.html` except `/assets/` and `/config.json`; `immutable`
for a year on `assets/`, `no-cache` on `index.html`, `config.json` and
`robots.txt`; assets go up first, then `config.json`, then `index.html`. 0.1.0
needs Tom's fresh yes.

**Known limits, waiting below us:**

- D15: Dannan's HTTP server closes at once after an answer given before the
  body's end, so a client can see a reset in place of our 401, 413 or 503 (502
  behind HAProxy, once in two runs). It recommends 0.17.0. No stopgap.
- A node exchanges about 29 head spaces, so a cluster holds under 30 tenants;
  from 0.9.0 a space past that converges by notice, and the loader logs it.
- Dagda: the largest file is one extent (G1); a download holds its whole object in
  memory (G2, D3); 4 uploads written at once on a node; a path is a tree key
  of at most 8192 bytes; a tenant's record at most 64 KiB; a new tenant's first
  count can restart under steady writes. Our needs for the large-object design
  of 0.10.0 are in [`2026-12-06-requests.md`](2026-12-06-requests.md), G1.
- Dannan: whole entries only (D1 to D3), no HTTP/2 (D8), content coding or access
  log (D13); D14, one address can hold all 256 exchanges (P3.6), in 0.16.0.

**Before live, not for the trial:** a key withdrawn while an upload runs is checked
at the request's head only; shutting a tenant off (a state in the record; allowed
with a member down; a member back from a cut reads the record before serving it
again; nothing of it answered or cached while off); the access log.

**For 0.2.0: closed prefixes.** Nothing built until the first install is out, and
the new record format's design goes to the coordinator first. A tenant's rule of
prefix, audience and scope: a path under it needs a Lugh token, judged before the
lookup, so a missing path, a redirect and the fallback answer the same 401;
`no-store`. Tir Admin's one path is `/config.json`, audience `tir-admin` (a second
verifier; a token's audience is a list that must contain it), scope
`tir-admin:read`, plain Bearer. 503 without Lugh's keys only for a request with a
token, the same on every closed path; 401 without one. A withdrawn sign-on stays
good on a cut-off member until its token expires: accepted. Until then a private
entry is 401 to everyone.

**Later:** react-router 8, when `tir-admin-ui` allows it; path scopes with sign-in
(`PathGrants`, a Lugh later than `04ec5b8`; the upload keys stay until then); the
intake asking `standing()` after `may_land`.

**Not proven:** a file replaced between the intake's last look and its removal; the
tests written with their code were not each watched failing.

**Standing.**

- The cluster: any free node, never a preferred one; nice 19; claim each step and
  release it. Each job runs in the background under `build/scratch/claimed.sh`,
  which stops it when the claim has gone or is asked for (exit 9). Two jobs on one
  machine are two claims. After a sync, touch every changed file on the node, as
  rsync keeps times. `build/remote.sh` exits 0 on a failed build: read the
  log's `PASSED` line.
- Shared prefixes are read, never changed: `/root/dagda-0160`, `/root/dagda-0160b`
  (admin-kit's, built on buildd in `admin-kit-src/build-kit2/release`),
  `/home/me/aonbharr/build-cbe0fbf78/prefix/usr` (others use ours: Lir, Lugh, Louhi
  and the coordinator are told before it changes), `/home/me/ath/next/prefix`.
- While a release is waited for: build against the upstream's develop in a private
  prefix on a feature branch; merge only after its tag; package, release and
  deploy nothing on an untagged pin. An integration fault goes to its session and
  the coordinator at once.
- `LLMS.yaml` changes in the commit of what it describes, and is read whole
  against the code before every release (`checker/check.py`, from
  `build/llms-venv`; `/Users/me/devroot/lir-develop-cluster/build/llms-yaml-order.md`).
  Open in it: `manifest` links for the siblings; `checked_against`,
  `distribution` and `project.version` with the first release.
- Dependencies are linked at the pins by `find_package`, never copied; `tools/ci.sh
  stack` installs them.
- What stays ours beside Dannan's admin kit: reading If-Match, both listings, and
  Retry-After on our 503s. `openapi.json` is the text the dashboard and the cases
  are checked against.
- The forge is decommissioned (Tom, 2026-12-27): nothing is pushed to it; GitHub is the one
  remote. The dependabot branch is kept.

## Open items

| Owner | Items | Waits on |
|---|---|---|
| Dannan | D14 in 0.16.0 (the coordinator, 2026-12-11); D11, D3, D2, D1, D5, D7, D4, D6, D10, D9, then D8 (nghttp2, approved), in that order; D12 beside D1 to D3, subject to Tom's word there; D13 (a record of each exchange) recorded behind the D-list, subject to Tom's word there | 0.15.0 (crypto ports), first in the cluster queue. 0.16.0 does packaging first, then the D-list in order, each with a design note first (Dannan, 2026-12-07). D11 (a MemoryOwner range beside Dagda's 257-271 and Ilmarinen's from 272, and message types from 512) rides in 0.15.0 if ready, otherwise 0.16.0. D6 covers the pull-through's streamed client. D3: a read answers `contract::Outcome<Bytes>`, empty piece the end; FileSource over `storage::FileSystem`. D4 after the Suite feeds listeners; D9 proof first. Takes the RFC 9110 tables as D1-D3 acceptance cases. |
| Dagda | The staged hold's shape (G7), a typed reason for an unfinished commit (G8) and a commit that waits for a number of holders (G9, which P3.3 waits on; Dagda puts it to Tom with 0.8.4's report), none with a release yet; G6 first, then G1+G2 (design to Tom), G5, G3 (contract change to Tom); sanitized `libdagda-asan-dev` and `libdagda-tsan-dev` (`/opt/dagda/{asan,tsan}`, arm64) with Dagda's first release on Dannan 0.16.0, which carries Dannan's sanitized debs (Dagda, 2026-12-07) | The G items come after 0.9.0, the v20 cut (now 0.10.0), retirement, the lease secret and 0.11.0 (the durable AcceptorStore); their release number is set when cut, and Dagda says then (Dagda, 2026-12-07). |
| Manannan | M1 (design first), then M3, then M2 (Tom's order, relayed 2026-12-07) | 0.6.0 (P0). Proving M3 by a real certificate needs a delegated test zone and Tom's go. |
| Lugh | L1 (path scopes beside `TopicGrants` in `client/scopes.h`), L2 (DPoP verifier in `lugh_client`, injected jti store and clock) | L1 is out, in `lugh-dev` 0.8.0 (Dannan 0.14.1 only); `may()` is the same rule as `scope_covers`, and Lugh's tools write normal-form prefixes. L2 after Lugh's P0. Lugh reports each landing. |
| Macha | Range parser and extent cutting move down | Its first minor after D1, D7 or G1 is tagged. |
| Ilmarinen | LFS onto G1, G2, D1, D3 | Those landing. Its G1 additions (refuse after the last byte, never buffer the object) passed to Dagda. |
| Aonbharr | A capability gap: a tenant's own page for a 404, as nginx's `error_page` gives; today a missing path is the plain 404 (the coordinator, 2027-01-01: listed, not in this release) | A release after this one; its design note first, with nginx's `error_page` as the reference. |

## Decisions

### A write is never made without saying how many hold it (the coordinator, 2027-01-01)

A tenant write that finds nothing to change writes nothing and asks the store how many members hold
the tenant's entries, as this node holds them or later: `made` with that count, or `unknown` with no
claim asked when it is not answered. Writing the same values again is refused: the later write of a
field stands, so it could undo another member's change. A stopgap `unknown` whenever nothing differs
is refused too: it would make every PUT that changes nothing a 503 for ever. "Already so" is a fact
of its own, never a zero.

### Green feature work merges (Tom, directly, 2027-01-01)

Green feature work is merged to `develop` and pushed without asking: the branch's gate (the
release build and the whole suite once on the cluster) passed at the tip merged. Tags, releases,
version numbers, live installs, force pushes and remote deletions still need his fresh yes. This
replaces "a merge to `develop` still needs Tom's yes" (2026-12-26) and the merge's wait for Dannan
0.16.0 and Dagda 0.9.0 (2026-12-25 and 26); the first install still waits for them. The first such
merge: `feature/cluster-model` at `8f06795`, as `af58dd8`.

### The administrators' route's statuses (the coordinator, 2027-01-01)

- A service's own code takes only a status of the contract's table (Tir Admin's `docs/admin-api.md`),
  and Dannan's kit enforces it; the table has no 410 or 501, and the contract is not changed. A
  withdrawn token or issuer is 404 `aonbharr.withdrawn` to GET and 409 to PUT (a PUT can make a
  record, so its refusal comes from the record's state); If-Held is 400 `aonbharr.if_held`, here and on
  the tenants' API, until `Call::if_held`; a second DELETE stays 200; an issuer never made is plain
  404 `not_found`.

### Testing, pushing and naming (Tom, relayed 2027-01-01)

- No mutation testing, a hard rule since 2026-12-31: "Do not perform mutation testing. This is a
  hard rule. Test once and be done with it." Scripted batches of breaks over finished code are
  that. A single hand-written break is fine ("Single breaks are fine"). From here on it is
  red-green-refactor: a new test fails at its own commit, then the code is written. "A case that
  is not red is owed a break of its own" is dropped. Why: red first already proves each test.
- A filtered run never gates: the whole suite runs once after the named cases.
- The forge is decommissioned fully (2026-12-27): push to GitHub only.
- No repository but the code-query tool's own names that tool; no machine names or private
  addresses in tracked files (build machines, where needed, are builda to buildf).
- blackraven.co.nz (the coordinator, 2027-01-01): none of our three gaps is built for it (a
  browser's ECDSA certificate, port 80, ACME). HAProxy ends TLS with ECDSA on each node, certbot
  issues by DNS-01 with no key copied and RSA refused, port 80 redirects, and Aonbharr serves on
  loopback, on Tir Admin's install plan, steps 4 to 6. Why: two sites, one way of installing.
  Dannan's develop has the two-certificate listener (`CertificatePaths::classical_chain`); a
  member that ever faces browsers directly needs only our wiring. A page of the site's own for a
  404 (nginx's `error_page`) is a capability gap of ours, listed, not built.
- Machine names in tracked files: the coordinator's set mapping (build machines to builda to buildf,
  live nodes to forge1 to forge4, the home folder to `/Users/me`, private addresses to documentation
  ranges) is kept in `build/live/names.md`, private. Write no new names. History was rewritten to it
  and force-pushed (Tom: "Rewrite and force-push", 2027-01-01); the old-to-new commit map is kept in
  `build/live/`, private, until Tir Admin has mended its notes. The old history on the build nodes is
  deleted (Tom, 2027-01-01).
- GitHub's `refs/pull/1/head` and `refs/pull/2/head` keep old commits: Tom, "Leave them"
  (2027-01-01). Not raised again.
- A request to host a site changes nothing live by itself: DNS, certificates, mail records and
  installs wait for Tom's answer to each step, put to him through the coordinator.

### Claims on names given up (draft 4g, 3.7, entry 115; ours, 2026-12-26)

- A claim's value is the tenant's identity and the merged version of the field that asked
  for it. Any node gives an old claim up, by a compare on that one key with the value it
  read, when its own copy of the field is later than the claim's version, the tenant asks
  for that name nowhere, and the name it asks for now is decided its own, or the tenant has
  ended, or another asks for the old name. So a crash of the node that made the change
  leaves no name held for ever, and a node with an old copy frees nothing still wanted.
- A tenant that takes a name back writes its claim again with the later version.
- Our condition, sent: a claim is also given up when the field asks for no name at all, as
  when a host is dropped with none in its place.
- A tenant not known here is no evidence. A claim whose version no copy has, its write lost
  with its node, is freed by an operator's act (`names/claim_release.h`). A node can say only that
  its own copy has not seen the asking, so the operator decides, and frees nothing a tenant asks
  for here. Freed wrongly, the name is claimed again when the asking arrives.
- A claim an opening did not take, or a set of claims opened with no store (4.7, 4.9), needs no
  choice of ours: the claims are worked out again from the entries.
- A host whose field is later than its claim is shown `waiting` and served all the same
  while the decided claim is the tenant's: two sides of a split may both have added it, and
  a host served must not go dark for want of a majority. Sent as our reading.

- How a version is judged: Dagda's `EntryVersion` (its contract header, version 10) is opaque
  and never compared by a host, so the store is asked what its copy has seen. A claim keeps
  the identity, the entry that asked (`made`, `name` or `host/<host>`) and that entry's
  version. A tenant's field can be two entries, what it was made as and a later change, so a
  claim is given up when the copy has seen the entry that asked and the tenant, by all its
  entries, asks for the name nowhere. `cannot_say` and `not_seen` free nothing. The end of
  a tenant needs no version, as its mark is never removed.
- A claim is confirmed only while it names the entry that asks now, at the version that
  stands; else it is written again. `Covering` does not tell "it stands" from "written
  since"; Dagda's flag for it is `CoveringRead::stands_now`, in its header's revision 3. A host compares by the flag, never by a version's bytes.
- The entries are read after the look at the versions, never before: older entries would show
  a name taken back as one given up.
- Each node waits between one and two seconds, drawn at random, from a wake to its pass: all are
  woken by the same change, and the one that made it is to be done first. A wake while a retry
  is waited for brings it forward, as what changed may be what was lacking.
- The administrators' seed (entry 128) is written by the node that ran the founding act and no other.
  In any other case the design names, an operator starts it. Whether the old
  state had administrators is judged once and written first, so a run cut short does not take its
  own first records for the old state's. A seeded issuer's identity is of the founding's id and its URL.
- **A credential unknown on a copy that is not whole is 503, never 401** (2026-12-26, ours): such a node
  has not heard of every administrator, and a 401 would send its bearer to sign in again. Whether the
  copy is whole is read before the search, so one made whole meanwhile is not taken as searched whole.
  One the copy does know comes in, and the reason goes to the log only.
- A GET says of a claim what a write's answer does (2026-12-26, ours): one held by an entry since
  written over is `waiting` until it is claimed again, though its host is served all the same. Two
  answers for one claim would send an operator looking for a fault that is not there.
- Removing an administrator is final (Tom, 2026-12-26): the mark beats any later edit and is
  kept for good, and letting the person in again is a new identity. `node/administrators.*`
  does this already.
- Removal stops a node's break-glass too (Tom, 2026-12-26: "Removal stops it"): a token or an
  issuer that the node's copy of the cluster's data shows as removed is not let in by the node's
  own setting. The way in is then a new one in the file. A node cut off honours its setting until
  the removal reaches it.
- Every merged space of ours is opened with its rule named, never on the library's defaults
  (Dagda, 2026-12-26): the default of a space founded on 0.9.0 is not that of an older one.

### The operator's files over merged tenants (2026-12-26)

- A file to add a tenant holds the identity it is to have, drawn by `add-tenant`, and
  `TenantWrites::add` is given it and draws none. An add whose end was not learnt, or that a
  crash cut short, then writes the same keys when it is made again, never a second tenant;
  and one that has since ended is not brought back.
- An add found made already has its claims asked for again, since the first try may
  have ended before it asked.
- A change's file, before the write, is given the identity it is made to and what the
  fields it names held. Made again, it is made only while they hold that still, and is
  otherwise left and named. So a crash never undoes a later change to those fields, and one
  to other fields does not stand in its way, as the record's version would.
- A change is judged by values, not versions, so one made again after another has put the
  old values back is made. The file could not tell that from a change never made.
- No other member is asked. The log says how many hold the write of how many sought, and
  which claims are not had, by name: the operator must act on them.
- Two tenants of one name, made on two sides of a split: a change by name is left
  and named, as the name does not say which.

### The spread's record (Tom, relayed 2026-12-26)

- The record is the stack's web standard, `CLAUDE-STYLE-2026-web-and-api.md`, 1.5 (1.9 for
  CORS), with Tir Admin's `docs/admin-api.md`. The header and the field appear only when
  short; a short change with no resource answers 200 with only `spread`; no resource has a
  top-level `spread` of its own; several writes report the fewest held.
- The design's text that counts is draft 4g as read here (`6cbc000e`). The headers to write
  against are Dagda's `2bd42dd22` (`ClassedWrite::spread`, `SpreadEvidence::members`,
  `ensure_local`) and Dannan's `e34cf0bb`.

### The cluster design (Tom, 2026-12-25 and 26, relayed; rounds 12 to 31)

In the conformance note, with the reasons. In short: a plain upload never needs a
majority; a tenant's fields are merged, its name and hosts decided claims; a conditional upload is
decided; two clusters never merge; an operator founds, once; stable parts are
built now and the several-keys rule waits for its model.

- **A tenant is merged fields and single-key claims** (the coordinator, 2026-12-26,
  from the design's 3.7). Why: a cut-off node must be able to make and change a
  tenant, which a record decided whole cannot. It replaces `keep_both` for tenant
  records, below, and the record decided with its claims in one change. Its cost: a
  change of several fields can be seen part way for a moment.
- **A renamed tenant keeps its old name until the new one is confirmed**, unless
  another tenant asks for it (2026-12-26, the design's 3.7). Why: a rename that
  loses would leave it with no name, and two that swap would wait on each other.
- **An upload's sought count is its whole set, at every level** (2026-12-26), in reach or
  not, so `persisted` on a node cut off says `held=1, sought=3`. Why: the design bounds
  the count by the members that may hold the class, and a client is told what is
  missing, not only that its level was met.
- **A tenant write is made at once and never spooled** (2026-12-26). Why: a merged
  write needs no other member, so there is nothing to wait for on disk. A second
  write of one tenant on one node is `busy`, or both could pass one If-Held. A
  tenant with an unreadable entry can still be ended, or it would stay for ever.
- **What a tenant was made as is one value, and each change a key over it**
  (2026-12-26). Why: merged keys arrive one by one, so a tenant made as many keys
  could be served before its security headers were there. An upload key is known by
  its verifier, because a withdrawal always wins and an operator must still be able
  to give an old id a new secret. A tenant with an entry that cannot be read is
  not served: serving it without that entry would undo a change in silence.
- **The one-node level is named `persisted`** (2026-12-26): the name Dagda gives
  the same promise, and the stack uses one set of names. It is the tenant's to
  choose and never the default, as the file is lost with the one disk. It replaces
  the specification's "never `persisted`" (R9: a host offers a one-node level).
- **A plain put keeps this node's own condition until its last try** (2026-12-26):
  it keeps the path bound and `replaced` exact, and refuses nobody.

- **A node that has not loaded the tenants says so** (2026-12-24): 503 with
  Retry-After until the first whole load ends, never an empty set taken
  meanwhile. Why: an empty set answers 421 for every host, which says that no
  tenant has it, and a member that is away may hold one. Its cost: the first
  load of a new cluster waits for every member of the roster (item 3).
- **A path keeps the later write; a tenant's record keeps both** (Tom,
  2026-12-24, asked directly), for writes made on both sides of a split, with
  Dagda 0.9.0's register rules. Built on `feature/keep-both`, unmerged.
  - Paths take `later_write_wins`, by name. Why: it is PUT's ordinary meaning
    and nobody has to step in. Its cost: a write answered 503, kept by too
    few, can win at the heal over an earlier one answered 201.
  - Tenants' records take `keep_both`. Why: a withdrawn key or a security
    header must not be undone in silence. An administrator settles it, and
    that step is ours to build. Proposed: a retired record beats any other;
    otherwise a value is served, each node warns, and the operator's next
    change settles it, naming every token; the witness compares whole entries.
    The design is the namespace note's "Two records for one
    tenant".
- **The cluster port is forwarded at every site** (Tom, 2026-12-24), not at
  one: a member that restarts can then join through any other, so no site is
  special. The forwards are Tom's to make; UPnP stays off.

- **A stood-down member is not asked, and the rosters must agree on it**
  (Tom, 2026-12-22). `aonbharrd stand-down` is Dannan 0.15.0's
  `Nodes::stand_down`, run on each live member. A tenant add or change
  asks only the members that vote, and the members each has stood down go
  into the holding the members compare (format 3), so a change is refused, naming the
  members that have not stood the dead one down, until every live member
  has. A member that returns votes again and is asked again. Why: one dead
  machine otherwise blocks every tenant change until it returns, and a
  member that still counts it would ask a different set.

- **The cluster list takes `cursor` and `limit`** (2026-12-14): the
  contract's lists page with them and the shared Overview asks
  `/api/v1/cluster?limit=50`; a list bounded by design may answer whole,
  which does not let it refuse the parameters. The document and the
  stand-in page it like any list. The route itself is Dannan's kit's.
  Tir Admin's `admin-api.md` now says so (develop `44623b6`): a bounded
  list takes cursor, limit, sort, filter and q, and pages by them; with no
  limit it may answer whole. Tir Admin has told the coordinator, for the kit.

- **The admin API writes tenants through a request on the intake** (Tom,
  2026-12-14): `TenantIntake` gains a second entry, a record or a change
  with the version read, whose completion is called once every member
  holds it, so POST answers 201 and PUT 200 with the tenant and its ETag,
  as the contract asks. One writer, under the same lease and witness as
  the files. A request not confirmed by its deadline is 503 `unavailable`
  with Retry-After; the client reads back with GET, and If-Match makes a
  retry safe. Not chosen: a file and 202 (the contract has none), or
  holding the writes for Dagda.

- **The store's key comes from the cluster key file loaded as version 1**
  (2026-12-14): Dagda develop takes the key from the root, and the v1
  derivation (SHA-256, HKDF-SHA256, Macha's `macha/storage/v1` label) is
  what Dagda's `dagda_migrate` and Macha use, so a node's data stays
  readable. It is Dagda's bridge until its data is re-sealed; the root logs
  a WARN at start, as Dannan's v1 rule asks. A missing or unreadable
  `cluster.key` is refused by its setting.
- **Uploads keep the tenant's durability** (2026-12-14, the coordinator's
  ask), never below `replicated`; only the names registers wait for Dagda's
  majority.
- **An acknowledged upload is on a majority of its replication set** (Tom,
  2026-12-24, through the coordinator: "hosts that promise survival of a node
  loss (Aonbharr) use `replicated`"). Dagda's levels do not change; a write
  short of that is kept, not dropped, and its client is told 503. How we meet
  it is the coordinator's and ours: `durable` waits for every member present
  and for that majority, members away counted, so it is never weaker than
  `replicated`. A path entry needs the same of its register's commit, which
  waits on what Dagda's answer reports, and a settle, which waits on Dagda's
  draft.
- **`replicated` is the default level, for tenants and for the console's**
  (2026-12-24, the coordinator, from Tom's answer above; it replaces the
  `durable` asked for on 2026-12-14). `durable` waits for every member of the
  file's set still counted as live, so with four copies on four nodes a
  stopped node had every upload answered 503 until it was counted gone: seen
  at once and for 31 s after a clean stop (Dannan's `dead_after` is 30 s), the first with three of four copies on
  disk. `replicated` needs the majority alone, absent members counted, which is
  what P3.3 promises. A tenant may still choose `durable`, by
  `tenant.durability`; the documents say what each promises, the upload's
  answer says how many disks hold the file, and the changelog names the change.
- **The copies kept of each file are the operator's, `storage.data.replicas`,
  with no most of ours** (2026-12-24): 3 by default, Dagda's own number, at
  least 1. Dagda keeps no more than there are members, so a limit here would
  only be ours. Named as Macha names it (`replicas`). A node's setting and not
  the cluster's, since Dagda reads it at start on each node; the documents say
  it must be the same on every member.
- **A directory is sorted on another field by an index of Dagda's** (Tom,
  2026-12-14): not a scan of the whole directory per page, and not path
  order only. Asked of Dagda as G10; until it lands, a sort on any field
  but `path` is `400 invalid`. Filtering and `q` go on in path order, a
  bounded stretch per request, a page short or empty with `next` still
  given.
- **Every write acknowledged to a client waits for a majority** (the
  coordinator, 2026-12-14, on Dagda's finding): Dagda's
  `RegisterOptions::majority` on the names tree and the tenant registers;
  a commit short of it is not acknowledged, and nor is a put made again
  that finds that commit standing on this node alone (2026-12-23): it is
  written again, so that a majority holds it before the client is told. What
  is written again is the record found, unchanged, at its version: the retry
  confirms the first put and makes no new one (2026-12-24). Of
  two members both are needed: with one away every write is a 503.
- **The header-line bound is one setting, applied where we store or key**
  (the coordinator, 2026-12-13, rule 3): `http.header_line_bytes`, nginx's
  8 KiB by default, refused past Dagda's tree key bound and following it when
  Dagda lifts it; readers of stored data bound only by Dagda's bounds. No
  per-line bound on other fields and no Dannan item for one: accepting a
  longer line than nginx is no gap, and Dannan's total head bound protects
  memory. Bring it back only with a real client that needs nginx's 400/414
  split.
- **The witness names whom a member lags and whom it did not hear from**
  (2026-12-13): the holding's format 2 carries both sets, so a refusal says
  where it lies; a current member names none, refused on encode and decode.

- **Everything planned is in the version in work, 0.1.0** (Tom, through the
  coordinator, 2026-12-13, correcting a relay that had it backwards): "we
  only plan one minor version ahead." Leaving a feature out is a deliberate
  descope, proposed to the coordinator with its reason, who takes it to Tom.
  Settled (Tom's rule, through the coordinator, 2026-12-13: "if they need
  functionality that isn't there, they hold. If they can build on 0.15.0,
  they should, now."): the browser fallbacks (the dual listener, dannan-ca
  certificates), the admin kit's real credential check and D14 wait for
  Dannan 0.16.0. 0.1.0 was to release on Dannan 0.15.0 with the rest; since
  2026-12-25 the Dagda release it needs is itself on 0.16.0 (below).
- **A release only for new functionality or a need** (Tom, through the
  coordinator, 2026-12-13): "there should only ever be a release if we have
  new functionality or something needs it." Fixes alone wait for the next
  release that qualifies; staged or tagged is no reason to ship. Asking the
  coordinator for a version names the functionality or the need. Aonbharr's
  next, the listeners on Dannan 0.15.0, is new functionality. Amended the same
  day: "Or, if there's software in the wild and it's a bug fix - but not 10
  patch versions for ten bugs - one patch version for 10 bugs." So a patch
  release may carry fixes to a version in use, batched, never one per bug.

- **Serve on Dannan 0.15.0; 0.16.0 only for what needs it** (Tom,
  2026-12-13). He overruled the coordinator's one-repin rule ("They should
  release on 0.15 now because it exists. They wait for 0.16 if they need 0.16
  features."), and replaced his earlier "Wait for 0.16.0", which had been
  asked on that rule. The listener and `stand_down` are in 0.15.0; the browser
  fallbacks, dannan-ca certificates and the admin kit wait for 0.16.0.
  Overtaken for the first install on 2026-12-25 (below).
- **No version step without the coordinator's fresh yes** (the maintainer,
  through the coordinator, 2026-12-13): no tag, bump, release, package or
  announcement without asking first and a yes given when the work is done,
  planned releases included; a version due is put to the coordinator with
  what it carries and why it cannot be folded into a later one. Gates and
  test runs go on. This replaces the standing word to merge, tag and push a
  passing patch or minor release.

### The shape of the admin interface (2026-12-25)

Tom's ruling, relayed by the coordinator: an admin interface does not care what
name it is served under, since each is only a container for its system's plugin,
which Tir Admin can combine; and all use the common library and look alike. The
coordinator's decisions on it, which Tom may overrule:

- **The standalone page mounts the plugin's own module.** Tir Admin writes one
  standalone host in `tir-admin-ui` for every project; ours replaces
  `dashboard/app/main.tsx`. Today's page is not served by `aonbharrd` and has no
  sign-on, so nothing is lost by the change.
- **It signs on through Lugh only**, so that Aonbharr keeps no passwords. No page
  has a field for a token or carries one in its files (Tom, 2026-12-13);
  `admin.tokens` stay for programs calling the API.
- **`admin.origins` and `admin.issuers` stay**: they are configured trust. A route
  that sets or reads a cookie takes only the `Origin` that is `https://` and the
  `Host` asked; one that answers a bearer token and sets no cookie takes the
  configured origins too. Dannan's kit refuses any other with 403; we write none.
- **Choosing a tenant by Host is outside the ruling**: it is a web server's work.
- The page heading is asked of the library; the tenant settings form stays ours,
  built from the library's components.

- **Served at the root of its own host name; no code assumes the root** (Tom,
  2026-12-25: "No, drop path. Just domain. But - write in such a way as the
  resulting SPA does not assume it's under the root").
- **Real paths, an injected base, refresh and hard links** (Tom, 2026-12-25:
  "Proper grown up RESTful paths, no amateur-hour hash or query routing, real paths,
  path base injection (that's what the admin shell is for), refreshes work properly,
  hard linking works properly. No exceptions."). A list's search, sort and cursor
  stay in the query, being a view of one screen (the coordinator).
- **The design is Tir Admin's `docs/admin-base.md`** (its repository, `c8875e4`),
  accepted by the coordinator (2026-12-25), the one reference. The console's install step writes the
  base into its page before the upload, as we recommended: a file is served as the
  bytes stored, which its ETag and ranges rest on. So we build nothing to serve the
  console. A tenant's fallback answers every missing path but its exceptions, a path
  with `%2F` or a last dot too (by reading; Tir Admin tries it on the trial); it
  cannot be kept to one base, and need not be.
- **No admin page merges, ships or is tagged before the library's source check and
  the routing tests are green** (the coordinator). Those need the library's part and
  Dannan 0.16.0 (planned for 0.17.0 at first).
- Our gaps against it, read in the code, and the order accepted for mending them,
  after the trial and once the library's part is there:
  1. browser tests on the built admin under a base that is not "/", red first, as
     the design's item 11 lists them; we have none;
  2. the Paths screen keeps its directory in the query (`?under=`): it becomes
     `tenants/:id/paths/*`, each segment written by the library's helper, as a file
     may be named `~`; `screens.tsx` names "/" for the Overview's link. The admin
     API's own addresses need no such spelling: the one name in them is a tenant's
     id, which is only `[a-z0-9-]`;
  3. the shared host's page: `main.tsx` has a router with no base, `index.html` a
     fixed script path, and aonbharrd serves no page on the operations listener;
  4. the manifest's `entry` loses its leading slash, in our build and in
     `read_console_module` together; the console refuses the old form from its 0.2.0.
- **Dark and light** (Tom, 2026-12-25), both the library's; no colours of our own.

The coordinator drafts the web standard's amendment for Tom; nobody else edits it.

### Lugh's tokens at the admin API (2026-12-25)

- **The configured tokens and Lugh's stand behind Dannan's `admin::FirstOf`, in
  that order.** The first that resolves answers; an issuer whose keys are unread
  is 503, never 401. Louhi does the same, and nothing of ours is written for it.
- **`admin.issuers` lists the issuers trusted, matched to `iss` exactly;
  `admin.issuer_ca` names the PEM roots their HTTPS chains to**, the system's when
  empty, and is refused without an issuer. The audience, Lugh's scope prefix and
  the kit's service are one name, `aonbharr`, and no setting.
- **A call to an issuer has two named relaxations, `issuer.groups` (X25519 or
  P-256) and `issuer.peer` (a classical certificate)**, each logged at WARN and
  refused by a setting: P0 names what an outside end cannot do. The classical
  signatures are offered even when refused, so that the certificate is refused by
  name and logged.
- The root makes `lugh::client::RelyingParty`, starts it, and stops it after the
  servers and the kit.

### Dannan 0.16.0 waits for its placement design (Tom, 2026-12-24, relayed)

`feature/admin-kit` goes on being built and tested against Dannan's develop,
unmerged.

**The first install waits for Dannan 0.16.0 and Dagda 0.9.0; the merge no longer does** (Tom,
2026-12-25, "Hold the releases", and 2026-12-26, relayed): the two carry the cluster
design, and the kit items that were to be 0.17.0. This replaces waiting for 0.17.0. The
install is to have the dashboard, whose checks need those items and the library. Its
cost: nothing is served on the live nodes until then.

### Any number of nodes, none special (Tom, 2026-12-24, relayed)

"All projects that store data need to be: any number of nodes. nodes can come
and go. nodes add redundancy and capacity. No node special, no (permanent)
role special." The coordinator has accepted our audit, made from the code, and
orders the fixes with Tom; no code is changed for it before that. Met: no node
or permanent role is special, file bytes are spread by capacity, and a node
serves a file it does not hold. The gaps:

- A: a tenant change needs every agreed member; a majority on Dagda's 0.10.0
  line.
- B: no test has a node join a running cluster or be retired from one: a
  trial on real members, in the coordinator's sequence.
- C: path entries are whole on every node and grow with content, so a node
  adds no room for paths: register spaces on replica sets, in Dagda, on
  Dannan's placement and transfer (0.17.0); then our lookups, listings and
  counts go to a holder. Tenant records are whole on every node too, and that
  is no gap: they are small settings that every node reads. Tom, relayed the
  same day: "there are valid cases for full replication."
- Smaller: `storage.data.replicas` is each node's own setting; every node needs
  a DATA directory; a fetched file is held whole in memory (G2) and not kept.

### Post-quantum only where both ends are ours, in the next minor (2026-12-13)

Tom, through the coordinator: "move all encryption that we control both ends
of, and all certs we run, to PQE ASAP with minimal fallbacks, then retire the
fallbacks." For Aonbharr this is the listeners' minor on Dannan 0.15.0: our
listeners offer only X25519MLKEM768 and ML-DSA-65. Each fallback is a named
relaxation with a refusing setting, a WARN on each use and a retirement step:
the browsers' WebPKI ECDSA certificate (retired when a WebPKI CA issues ML-DSA
that browsers accept), X25519 alone for browsers (retired when those we serve
offer the hybrid), plain HTTP on loopback (retired when the proxy speaks our
TLS). Node-to-node is Dannan's and comes with the repin; upload keys are a
keyed hash. Outside origins and S3 clients (SigV4, HMAC) are external.

A list of key exchange groups puts `/`, never `:`, between the hybrid and
X25519 (the coordinator, 2026-12-24, from Louhi's finding: on OpenSSL 3.5 `:`
joins them into one tuple, and a client able to do the hybrid may settle for
X25519). None of ours is affected: both listeners offer the suite's one group,
and no setting names another. When `aonbharr_x25519` is built, its first case is
that a client offering both ends on X25519MLKEM768.

### Tom's answers of 2026-12-13

- **Security headers.** The ten named headers stay, each set or turned off
  per tenant, and a tenant may also add other response headers by name. A
  refusal list keeps out those that would break HTTP (framing, connection
  and caching fields the server owns). Why: "configurable per tenant" meant
  more than values. Designed and tested first, its own commit, after the add.
- **All four live Macha nodes, by hand** (Tom, directly, 2026-12-23, asked
  whether three and which; it replaces the yes for one node), to serve Tir
  Admin's console, once Dagda's majority release is tagged and our full gate
  passes on it. Why: one node's loss would lose the site. Kept
  at four on 2026-12-24, told that a change needs three of the four. Nothing packaged; the admin API refuses every request until
  the 0.16.0 kit.
- **The slow lease test is mended before the add is committed.** Done:
  the fixture sets Dagda's own lease term (`LeaseOptions::absence`) to a
  minute; nothing was asked of Dagda. Why: time is stepped, never slept,
  and an 11-minute case taxes every suite run.
- **Pushing.** Once the full suite passes, merge into `develop` and push to
  GitHub only: the forge is decommissioned (Tom, 2026-12-27).

### The admin API is the common shape (2026-12-13)

Tom's rulings, through the coordinator: every Tir service serves one admin
API shape (`../tir-admin/docs/admin-api.md`, normative) and its plugin is
built on `tir-admin-ui` at the console's tag; auth is always a plugin, Lugh
only one of them, so Aonbharr runs on Dannan's minimal token adapter without
Lugh. Why: one console draws every service alike, and no service needs a
Lugh deploy. Until Dannan 0.16.0's kit, the root wires only a check that
refuses every request; the scope-granting fake is in tests; nothing with these
routes is packaged or deployed before the kit.

- **The dashboard is tested against a pure stand-in, checked by the
  contract and by `aonbharr/admin/openapi.json`** (2026-12-13, mine, on the
  coordinator's "go on with the dashboard tests"). Why: the stand-in is what
  every screen test runs on, so it must answer as the daemon will; a pure
  handler gives each test fresh state with no server, and one OpenAPI file
  is the contract the daemon later serves. The tools are Lugh's and
  tir-admin-ui's (Vitest's browser mode), so no new kind of dependency.
- **The Tir Admin plugin now, read and write** (Tom, directly, 2026-12-13).
  Built while cores are awaited, the tenant change first. Scopes
  `aonbharr:read` and `aonbharr:admin` (read-only screens need the first,
  changes the second). CLAUDE.md names `tir-admin-ui`, by his yes.
- **First serving is on live Macha nodes; the listeners still wait** (Tom,
  directly, 2026-12-13, asked to see Aonbharr serving that day). He chose:
  one live Macha node rather than a trial on the build Pis first; no
  loopback listener ahead of the repin ("The listeners wait" stands);
  and the tenant change finished and committed before the serving work. So
  serving comes after the repin to Dannan 0.15.0 (Tom, 2026-12-13, "Serve
  on 0.15") and the listeners. Until
  there is a package it is a hand install, with his yes in the
  installing session and the coordinator's rules (one node at a time, a way back,
  nothing that restarts Mimir).
- **Plain HTTP on loopback is a named relaxation** (Tom, directly,
  2026-12-13). A listener bound to loopback behind the node's own TLS front
  (HAProxy, which holds 443) may serve plain HTTP. Like every relaxation it is
  logged WARN on each start, and a setting refuses it. A listener on any other
  address stays post-quantum TLS only. It is built with the listeners on Dannan
  0.15.0, not before. As written (2026-12-14): the relaxation `loopback.plain`,
  the same for both listeners; a listener with no certificate on `127.0.0.0/8`
  or `::1` serves plain HTTP; a host name, a wildcard or an IPv4-mapped
  address is refused, since what a name resolves to is not known at the read. Until then the console's files are returned by HAProxy
  itself (Tom, in Tir Admin's session), and Tir Admin is told when the
  listeners are merged and packaged.
- **Adding a tenant needs every member, as a change does** (the coordinator,
  2026-12-11). It is written only when every agreed member answers and none
  holds a record of the id, under the lease for changes, and is said to be added
  only when all hold it. A retired tenant's record is emptied and stays for good,
  so an id is never used again. Why: a write made without asking could be the
  later of two and so stand over a retirement. The answers protect, and the
  lease only puts writes in order.
- **A race is shown by a test that forces it** (Tom, 2026-12-11): found by
  reading, run once, never by repeated runs or many seeds. An order that cannot
  be forced is a missing seam, and the seam is the work.
- **A change needs every member and a lease** (the coordinator, 2026-12-11,
  for the trial; decided again on 2026-12-24, and kept for the live install:
  a member cut off with an old add could bring back a retired tenant, and Dagda
  checks a condition on the writer's view alone. With a member away only
  tenant changes are refused, not files or uploads). `caught_up` alone
  compares nobody once the roster has dropped the peers, a register's
  condition is checked on this node's view only, and a register commit ends
  when the writer alone holds it. So a change is made under a Dagda lease,
  only when every member of the agreed roster answers; it is "changed" only
  when every member holds it; and a rerun never puts an older value over a
  newer one. The limit that stays, until G3 and G9: a holder paused or cut
  off for over 10 minutes between its read and its write can still write. So
  the operator makes one change at a time. Each node keeps its own agreed
  roster and it is not gossiped, so the members must also agree on the roster,
  or a node with a shorter one would ask too few. No `retire` command: it is
  local to a node and undone by the machine's return; the operator's command
  is built on Dannan 0.15.0's `stand_down`, and until then the member is
  brought back. A failed round's wait is shortened by up to half by an injected
  draw, so that two nodes that failed together do not retry together. A check of the clock before the
  write was turned down: it narrows the window and does not close it.
- **Home and name** (Tom, 2026-12-06): the file server and CDN edge is
  Aonbharr, its own project; Macha keeps media serving and moves its
  range and extent code down.
- **Scope and rank** (Tom, 2026-12-06): origin first, then pull-through
  cache; ranked after P0 and the Ilmarinen mission, so siblings build
  Aonbharr's asks after those.
- **Edges join in a roster role that does not vote** (Tom, D9): edges
  behind CGNAT come and go and would move the majority (spec 6.4, 9.2).
- **HTTP/2 through nghttp2 inside Dannan** (Tom, D8): the framing is
  intricate and the library well tested; TLS stays ours (spec 9.3).
- **Conditional uploads answer 501** (Tom) until Dagda's G3 gives a
  cluster-wide register condition; today's is per node (spec 5.1, 9.4).
- **Namespace writes are last writer wins** by Dagda's register stamp
  (spec 5.1).
- **Path scopes in Lugh, gzip only, S3 API after phase 3** (spec 9.5-9.7):
  back to Tom only if Lugh declines L1 or phase 3 raises S3.
- **Purge is a generation in a Dannan agreement register plus a bound**:
  a node serves cached state only while it has confirmed the current
  generation within the bound (spec 5.6).
- **Dependencies are linked, never copied** (Tom, 2026-12-07, to all
  projects): found by `find_package` and pinned by version; no fetched
  or vendored sources. Supersedes fetching Dannan and Dagda at their
  tags. Tom's answers: `-dev` packages at the pins (they exist and are
  linked); sanitizer builds link sanitized packages, and until those
  reach apt, sanitized installs of each pinned tag built by
  `tools/ci.sh`, as a release package carries no instrumentation.
  Pins stay exact and building never touches the sibling trees.
- **Dagda runs the collector, always** (Tom, 2026-12-07, relayed by
  Dagda): Aonbharr runs no collector, sweep or deletion pass of its own;
  what it keeps is named in a register's refs.
- **Coverage is uploaded nowhere** (2026-12-10). Every failed run of the
  hosted CI read that day failed only at the upload to Codecov: the
  repository has no token. Tom: find the cause and fix it here. The job
  still builds, tests and prints its summary; nothing is published.
- **Hosted CI runs for `develop` and `main` only** (2026-12-10; Tom's
  order to every session, through the coordinator), so not on Dependabot's
  pull requests. CI and CodeQL stay on, and are to work: a failure is
  traced and fixed, not switched off.
- **An upload key's verifier is an HMAC under the secret, with no slow
  hash** (2026-12-10): the secret is 32 random bytes, so there is nothing
  to guess, and the ids in it stop a verifier being moved.
- **An upload holds memory only while it is written, 4 at once, and only an
  unfinished commit is tried again** (2026-12-10): an object is up to
  16 MiB (law 4), and a write short of its copies is the client's to repeat.
- **A version's stamp is a string in JSON** (2026-12-10): it is past the
  whole numbers a JSON reader keeps exactly.
- **The spool's principal carries the tenant** (2026-12-10):
  `<tenant>/key:<id>`, as key ids are a tenant's own, and two tenants' keys
  of one name must not share a bound.
- **Files and operations are two servers** (2026-12-10): `/health` and
  `/api/v1/` on the files server would take those paths from every tenant.
- **A tenant that cannot be read makes a node degraded, not not ready, once
  the node has been ready** (2026-12-10): a new tenant is opened on every
  node at once, and would otherwise take them all out of DNS.
- **The listing names its tenant in the path and lists under a directory**
  (2026-12-10): `GET /api/v1/tenants/{tenant}/paths?under=/docs/&after=`.
  The operations server's Host names no tenant; and a bare prefix `/site`
  would reach `/sites`, past what a scope covers. An unknown tenant is
  answered as a key that opens nothing, so tenants cannot be found by asking.
- **A spool that cannot be emptied is tried again, 1 s to 60 s apart, for
  ever** (2026-12-10): nothing else would try, and a disk put right should
  need no restart. The node is degraded meanwhile, and still serves files.
- **No spool bound may be under one extent** (2026-12-10): an upload of one
  would never be admitted. The extent is the store's figure, handed in.
- **The listeners wait for Dannan 0.15.0, and its suite states their TLS**
  (2026-12-11, as first decided on 2026-12-10; doing them on 0.14.x was tried
  and does not serve: ML-DSA-65 certificates need Dannan 0.15.0). They offer TLS 1.3, X25519MLKEM768 and ML-DSA-65 and
  nothing else, and no other certificate is served meanwhile (P0). The two
  relaxations are Step 3's, so until then a browser is refused, and a client
  with OpenSSL 3.5 is not.
- **A single-page app is served by four settings, and a set is switched
  later** (Tom, 2026-12-11): a fallback file per tenant, which may be none,
  with prefixes left at 404; security headers per tenant; Cache-Control given
  with an upload; a tenant changed by `aonbharrd set-tenant`, as an upload
  key that leaks must not be able to turn the headers off.
- **The ten security headers keep their settings, and any other name is a
  tenant's but those HTTP answers for, 8 KiB together** (Tom, 2026-12-13,
  replacing the fixed list of 2026-12-11): a refusal list (framing,
  representation metadata, validators, caching, redirection, authentication,
  cookies, digests, Alt-Svc, and the `proxy-`, `access-control-` and `sec-`
  prefixes) keeps Set-Cookie and Content-Length out, and a proxy still
  refuses a response head past its buffer. Record format 3, change format 2.
- **Before a push that changes code, the clang step runs beside the release
  build** (2026-12-11): the release build is g++, which has no thread-safety
  check, so four hosted runs were red and nobody knew. The hosted result is
  read once after a push, when the run has ended; it is not watched.
- **The install names each library beside its `-dev` package** (2026-12-11,
  the coordinator's warning): a `-dev` package needs exactly its own
  library, and apt left to choose takes the newest patch, so the install
  would break whenever one is published.
- **Each listener needs its own certificate, and refuses a client bundle**
  (2026-12-11). Both speak TLS and nothing else, so a node without
  `<name>.tls.certificate` exits 2, naming it. `<name>.tls.ca` is refused
  too: nothing asks for a client's certificate, and a bundle passed over in
  silence would be taken for a check.
- **A tenant is retired, and a key revoked, by a write, never by a remove**
  (2026-12-11, the note's "Spaces"): what matters for access is stated by the
  newest record, not by one being absent.
- **No node is started on old state except as the operator's document says**
  (2026-12-11): that document is to be written before the first deployment.
- **A command of `aonbharrd` writes a tenant** (Tom, 2026-12-10): run as
  root on a node before Lugh's sign-in exists (Step 4), it writes the
  tenant's record and prints a new upload key once. Step 2 is then proved
  on real nodes, not on the simulated cluster only. The command leaves the
  record in the node's state and the daemon writes it at its start or a
  reload, as a command word runs before any node and cannot reach the store.
  It runs as the service's user, through `runuser` from root, and refuses
  when it does not own the state directory (2026-12-10): a file of root's
  own would be unreadable to the daemon after its key was printed as good.
  Its bounds (`tenant.entries_max`, `tenant.upload_max`) are required, with
  no default: a bound of nothing refuses every upload, and no record can be
  edited until Step 4.
- **The operations server listens on loopback unless told otherwise** (Tom,
  2026-12-10), so that it is never exposed by accident.
- **No bound of our own on the bytes downloads hold** (2026-12-11): up to
  256 exchanges may hold 16 MiB each, where the specification's 5.3 says one
  piece. G2's ranged reads make it one piece, and Step 4, before which
  nothing is released or deployed, needs G2. A bound until then would be a
  stopgap, and would refuse the readers of one popular file. If anything is
  to be deployed before G2, this is settled first.
- **An entry carries its upload's id** (2026-12-11), format 2: a commit that
  did not finish says no version, and equal content is no proof of whose
  record is found, so only an id of the upload's own tells a second try that
  its first landed. Format 1 is then refused: no entry exists outside tests.
- **A DELETE of nothing is a 200** (2026-12-10), so that a client repeating
  one whose answer it lost is not told 404.
- **An upload past the tenant's entry bound is a 507** (2026-12-10),
  refused before the body is read where this node's count shows it.
- **A digest field that is not what its RFC says is a 400** (2026-12-10),
  not ignored: RFC 9651 4.2 allows either, and a client that got its check
  wrong should be told. Only SHA-256 is checked; others are read past.
- **An upload holds no claim** (2026-12-10, supersedes the claim held
  until the put commits): Dagda's claims have no release, and the write
  itself keeps the object from the sweep for longer than any upload takes
  to commit. So an entry is committed only just after its object is
  written, on every try, and `garbage_grace` is never set (the namespace
  note, "Upload"). An unfinished commit is written and committed again, a
  bounded number of times.
- **aonbharrd refuses to start on a library version mismatch** with its
  headers: contracts are versioned and a mismatch is refused. The one
  row that is not exact (Tom, 2026-12-07) is the Dannan Dagda was built
  against, which need only share the running Dannan's major and minor:
  Dagda's package takes any patch of one Dannan minor, and Dannan keeps
  its ABI within a minor (packaged Dagda 0.7.1 was built on Dannan
  0.14.0; the nodes run 0.14.1).
- **Releases tag on their gate** (Tom, 2026-12-07, relayed by the
  coordinator and confirmed by him): a minor or patch release is merged to
  `main`, tagged and pushed as soon as its full gate passes; a major bump
  waits for his word. 0.2.0 tags when Step 4's gate passes.
- **amd64 packages as well as arm64** (Tom, 2026-12-10, through the
  coordinator: "we need intel versions of all the packages", in place of
  arm64 only, 2026-12-07). Built by a workflow started by hand for a version
  on GitHub's runner, never on the nodes or the Mac; the order is
  `../lir-develop-cluster/build/intel-packages-order.md`. Ours comes with the
  first package. The nodes and their gates stay arm64.
- **Phase 3 uploads are capped at one extent** until G1, rather than
  cutting content here.
- **Namespace and entries** (Tom, 2026-12-07, the design note's
  "Decided"): index documents as Apache, nginx and Caddy do (per-tenant
  name, default `index.html`, 301 to add the slash, no listings);
  Last-Modified is the upload's acceptance time; the entry bound is a
  per-node guard; tenant ids are Aonbharr's own text in Lugh's path scopes.
- **A refused open is settled by the watch** (2026-12-10): Dagda closes no
  space and opens each once on a node, and an open past its deadline may
  have landed, so a space that takes a watch is open and is adopted. No
  state of ours has to remember it.
- **The namespace moves its own view** (2026-12-10): a watch notice costs
  a local head read before the count follows, since Dagda's contract does
  not say a peer's commit moves the view a plain `get` answers from.
- **No listener until the root is complete** (2026-12-10): `aonbharrd`
  serves no files until Step 2's composition root has its listener, TLS
  settings, readiness and drain together. P0 binds every listener of ours,
  and one opened early would need a relaxation nobody has asked for.
- **An object no node present holds is a 503, not a 404** (2026-12-10): the
  entry says it exists, and a node that is away may hold it.
- **The path normal form decodes every escape of a character that may
  stand raw**, not only unreserved ones (2026-12-07, within Tom's design
  note): `/a%3Ab` and `/a:b` name one resource to any client, so they are
  one key; `/` and `%` stay escaped, as syntax. A `..` above the root and
  raw characters a path may not carry are refused, not repaired.
- **RFC 9110 cases are tables now, bound later** (Tom, 2026-12-07): D1-D3
  have no signatures before Dannan's 0.16.0 design notes.
- **Components reach the store through `dagda::Context`** (Tom,
  2026-12-07): injected from the composition root as the store port, and
  tested on Dagda's installed `SimStore` fixture, as Dagda's guide and
  Ilmarinen do. No Aonbharr interface over it: a fake would re-model
  Dagda's heads and merge, with one real implementation.

## The work, in order

Gates and proofs are the specification's section 7. Builds and tests on
the cluster under the claim board.

- **Step 2, origin within one extent** (needs D11; D3 to serve ranges):
  tenants, the namespace per tenant, the entry format, GET and HEAD, the
  upload API (one extent, spooled, checked, acknowledged at the asked
  durability with evidence), upload keys until L1; readiness, drain,
  access logs, Status; the composition root complete. Gate: P3.2, P3.3,
  P3.6; the IoC check.
- **Step 3, TLS and names** (needs D4, M3): certificates per tenant by
  SNI, certbot DNS-01 through Manannan, the two relaxations, the
  RSA-refusing deploy hook. Gate: P3.5.
- **Step 4, origin complete** (needs D1, D2, D5, D7, G1, G2, L1, M1):
  ranges and conditionals through D3, compression, signed URLs, Lugh
  sign-in, large files, multipart upload, the dashboard, the Debian
  package, deployment behind armed reverts. Gate: P3.1, P3.4 on the nodes;
  0.2.0 with the full local matrix.
- **Step 5, edge** (needs G6, D9, D10): non-storing members serving from
  Dagda's cache tier; purge generation, bound and API. Gate: P4.1-P4.3.
- **Step 6, pull-through** (needs D6): origins per tenant, RFC 9111
  caching, discipline 2, the origin TLS relaxation. Gate: P5.1, P5.2.
- **Step 7, HTTP/2, steering, HTTP/3** (needs D8, M2). Gate: P6.1.
