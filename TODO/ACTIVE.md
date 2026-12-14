# Aonbharr - Active Work

Last updated: 2026-12-14. `COMPLETED.md` is the record. The specification
is [`2026-12-06-spec.md`](2026-12-06-spec.md); the asks of the other
projects are [`2026-12-06-requests.md`](2026-12-06-requests.md).

## Resume here

Tom, directly (2026-12-13): carry on autonomously, commit and push as
required, ask interactively. `develop` (`134c430`) waits for Dagda's mend
before the merge. `feature/single-page-app` (`0a016b5`) and
`feature/listeners` (`6ea59d1`) are pushed to GitHub and the forge.

Uploads write content at the tenant's durability, `durable` by default and
never below `replicated`, which answers the coordinator's ask (2026-12-14);
only the names registers wait for Dagda 0.9.0's majority.

**Now, on `feature/listeners`:** `feature/single-page-app` is merged in,
and the repin to Dannan 0.15.0 and Dagda develop 021e87b3's node constructor
is committed (`bac6622`; `COMPLETED.md` has the gate). Until Dagda releases
that constructor, the branch builds only against the dev prefix
`/home/tom/aonbharr/build-dev/prefix/usr` on jupiter (`build-dev/release`).
The five failures left are Dagda's: the four intake cases, and
`NamesTenantWitness.ANodeCutOffNamesThePeersItDidNotHear` on develop.

**Dagda's faults, all with dagda-ee.** Fault 1 (a lagging node learns a
peer's newer head from the caught-up tracker and never fetches it) is
mended on Dagda develop only. The holders fault (a node cut off past
`dead_after` answers caught up with nothing compared) is mended in
`7a81c994`. The pair, run once each (2026-12-14; `COMPLETED.md`): with
maintenance on, 0.8.5 and `80ecf737` each give 4 of 5. The three heal
cases pass, and `AChangeIsMadeToWhatThePeersHold` fails on both. With
maintenance off, `80ecf737` gives 2 of 5: the three heal cases need fault
1's mend. The probe of the maintenance-on failure, sent to dagda-ee: the
heads are converged at generation 4 on both nodes, and the change lease
is stuck. One release fell short of its majority, and afterwards every
fresh acquire is "lost: no holder", a new fault of Dagda's. dagda-ee has
traced it (a release short of its majority hides the lease on the node
that made it, and nothing clears the mark) and mended it on Dagda develop
(`e0b77757`, forced test `1d361bdb`, red first); nothing changes here, and the intake's fresh acquire is right. The evidence
tree `/home/tom/aonbharr/build-086/aonbharr-src` carries the maintenance
patch and the probe; restore it from `*.orig`, `m-intake-src.orig` and
`m-witness-on.cpp` before another pair.

In flight: dagda-ee asked (2026-12-14) for a pair on their
candidate `0c8e95ba` against 0.8.5, the five cut-off cases, maintenance off
then on, from a clean export of `feature/single-page-app` `0a016b5` in
`/home/tom/aonbharr/build-086/spa-src` (script `pair-0c8.sh`, logs
`p-{off,on}-{085,0c8}-run.log`, summary `pair-0c8.log`); it runs in the
background under the jupiter claim. When it ends: send dagda-ee the counts
and log paths, with the `dagda.heads` log if `AChangeIsMadeToWhatThePeersHold`
is red on the candidate, and release the claim.

`feature/listeners` is at `3808bdf`, pushed: the root answers the admin
API on the operations listener with a check that resolves no credential,
`admin.page_max` and `admin.listing_visits` are settings, and PathsApi is
gone, its 11 cases restated in ServeAdminApi. The suite once at `3808bdf`:
354 cases, 349 passed, 5 failed, all Dagda's.

The admin API's tenant reads are written, as
[`2026-12-14-admin-api.md`](2026-12-14-admin-api.md) ("The tenant reads,
decided") says: `ListShape` in `serve/listing_query` (the paths and the
tenants), GET and HEAD `/api/v1/tenants` and `/api/v1/tenants/{tenant}`,
and the listing fuzz target driving both shapes. Nine new cases (five
ServeListingQuery, four ServeAdminApi) were seen red on stubs, then
green with the other 23 (`COMPLETED.md`). `964cefe` is pushed (both
remotes, 2026-12-14) under the maintainer's standing ruling: a liveness
fault of a released sibling may be named publicly; one that exposes data,
forges or loses a write goes to the coordinator first. `b9b49f2` onward
waits for one full suite run before it is pushed. Next: the tenant writes (POST and PUT with
If-Match), through a new request entry on `names::TenantIntake`
(Decisions, 2026-12-14). Its design is in the note ("The tenant writes,
decided": a request is a file, its completion follows the file, one
waiting write a tenant, `admin.write_deadline`; a PUT is the change
format 3 naming every setting, made to the version If-Match matched). Now,
in order: (1) change format 3 is done (12 of 12 change cases, 14 with
the fuzz smoke, `ci.sh check` 0; the tenant suites 101 of 105, the four
failures being the known Dagda cases); (2) the intake's `request()`, done at `99cf280`
(`NamesTenantIntakeRequest` 11 of 11; untested still, and owed a forced-order
case: a request's file refused in the round, `refuse`, is removed and
answered); (3) the routes POST and PUT, in progress and uncommitted: seven cases in
`test/serve_admin_api_test.cpp` (a fake intake, `send`, `settings_body`),
`admin_api.h` given `RequestWrite` and `body_bytes`, the root binding the
intake and its `request_deadline`, `admin.body_bytes` and
`admin.write_deadline` in `node/settings` with
`NodeSettings.TheAdminWritesBoundsAreTheOperators`, and the README. The
routes are drafted, not applied, in `build/scratch/admin_write_routes.py`:
build on jupiter once the pair frees the cores, see the seven red
(`ServeAdminApi.*:NodeSettings.*`), apply the draft, see them green. Owed
after it: the forced-order `refuse` case (hold the round's first look at
`tenants.d/acme` with `files.before_open`, commit a different `acme`
record directly as line 345 of the intake test does, open: duplicate,
file removed, an info line). The design: `AdminApi` takes a
`RequestWrite` function (`names::TenantIntake::request`'s shape; the root
binds the intake, the test fakes it and answers each outcome), and
`AdminOptions::body_bytes` (1 MiB, `admin.body_bytes`); the body is read
with `Exchange::read_whole` and parsed strictly (every field required, no
others, `cache` through `read_cache_control`, `durability` replicated or
durable, `headers` an object of strings) into a `Tenant`; POST requires
`aonbharr:admin`, its `id` the grammar's. Outcomes: made 201 (POST) / 200
(PUT) with the tenant and `tag_of`; duplicate 409 `duplicate`; absent 404
`not_found`; changed 412 `changed`; no If-Match 428
`if_match_required`; refused or a bad body 400 `invalid`; busy 503
`busy`, unavailable and unknown 503 `unavailable`, each with Retry-After.
A PUT's `matches` compares If-Match with `tag_of(decode(record))`
strongly: a weak tag never matches, `*` matches any record there is
(RFC 9110 13.1.1). The root sets `request_deadline` from
`admin.write_deadline` (30 s), documented in the README; (4) one full suite run, then
push; then the rest of the listeners list (below).

D3 (Dannan's body source) is settled with Aonbharr's four additions and two
last points (2026-12-14): a read past its deadline before the head is 503
with Retry-After, and `retry_after` and `read_deadline` sit in
`ServeOptions`. Nothing more is owed on it.

In progress, in order:

1. **LLMS.yaml** is brought current and rationalised before any release
   (Tom's standing order, relayed 2026-12-13). The capability gaps of ours
   (11 to 13, `writing_max`, `header_bytes`) are done: `COMPLETED.md`.
2. **The admin API's listing** is done and in the root (`COMPLETED.md`);
   its credential check waits for Dannan 0.16.0's admin kit. The Tenants
   screen still filters one page in the browser (`filterText`): it moves to
   the service's `q` with tir-admin-ui's list screens, once tagged. The
   shared Overview replaces ours when tir-admin-ui tags it.
3. **The tenant change's guards**, once the add's cases pass: each forced
   order once with its guard out (`build/scratch/guard.py <guard> out|in`),
   seen red: the lease (`AChangeWaitsForOneThatHasReadAndNotWritten`), the
   condition on the write (`AChangeHeldPastItsLeaseDoesNotUndoAnothers`), the
   second asking (`AChangeIsNotSaidToBeMadeUntilEveryMemberHoldsIt`), the
   rosters' comparison (`AChangeIsNotMadeWhileTheRostersDiffer`), the add's
   condition (`AnAddHeldPastItsLeaseDoesNotUndoAnothers`) and its second
   asking (`AnAddIsNotSaidToBeMadeAfterASplitBeforeItsWrite`).
   `ChangesAtOnceOnTwoNodesAreBothMade` stays and says it forces nothing.
   Then the results and the files to the coordinator.

Dannan's two-certificate listener landed on its develop (`aa420c14`, the
coordinator, 2026-12-13): `listen::CertificatePaths` gains `classical_chain`
and `classical_key` (ECDSA only), served only to clients that need it under
the relaxation `ClassicalTls::certificate`, counted in
`ListenerCounters::classical_certificates`; node settings
`<name>.tls.classical_certificate` and `.classical_key`. `feature/listeners`
designs against it. Dannan develop `44b496af` adds the HTTP handler guard (a
throwing handler logged ERROR, counted, 500 if nothing was answered) and
request heads of 64 KiB and 256 fields; `header_bytes` 32 KiB stays our
setting until we are on 0.16.0. Dannan's D3 note (`a24b7c82`, body source,
`Exchange::serve`) is reviewed: four points sent to the coordinator
(2026-12-14): a status other than 200 for error pages and fallbacks, Vary and
Content-Encoding kept on 304, Retry-After on a source's 503, and a deadline
on a source read.

Waiting on Dagda, in its order (no dates; it reports each step):

1. its commit 3;
2. landed (the coordinator, 2026-12-14): Dagda develop `021e87b3` on Dannan
   0.15.0. Built from `git archive 021e87b3` into
   `/home/tom/aonbharr/build-dev/prefix/usr` on jupiter, nothing installed
   system-wide, never shipped (Tom, "Build dev Dagda now");
   `feature/listeners` builds against it;
3. the mend for the four cases, which stay red, never retried, never
   relaxed (dagda-ee has both faults red in its own forced tests and sends
   the revision for a fresh pair when mended):
   `ATenantIsNotAddedWhileItsNodeIsCutOff`,
   `AChangeIsMadeToWhatThePeersHold`,
   `AnIdRetiredWhileItsMemberWasDownIsNotAddedAgain`,
   `NamesTenantIntakeOfThree.AnAddIsNotSaidToBeMadeAfterASplitBeforeItsWrite`;
   then they run once, with the cut-off witness case (the evidence tree
   restored first, as above). Also the stuck change lease above;
4. `RegisterOptions::majority`, in 0.9.0 (Decisions);
5. G10, ordered reads over a space's values, after 0.9.0;
6. the rest of 0.9.0 (wrap/2, DurableStore v2, the v20 layout prepare, the
   remaining post-quantum work). The prepare brings
   `register_migration_consumer(name)` and `migration_done(name)`; the
   namespace and tenant spaces are ours, and what it asks of us comes with
   its design, before it lands.

Then: the pin to Dagda 0.9.0 on Dannan 0.15.0, fixing only what it breaks;
the full gate (release and one `-fsigned-char` run), `ci.sh check`,
`LLMS.yaml` rationalised; the merge into `develop`, merged branches removed
from both remotes (`/Users/tom/devroot/lir-develop-cluster/build/branches-order.md`);
one Macha node by hand, telling Tom the node and how to reach it; 0.1.0 only
with the coordinator's fresh yes, naming the functionality.

**The listeners** (`feature/listeners`), on the development Dagda. Done
and pushed: the repin, the suite's `TlsTuning`, loopback plain HTTP, the
root building `Uploads` with ids from the suite's entropy, and the
handshake tests (the group and ML-DSA-65 served; X25519, P-256, MLKEM768
alone, TLS 1.2, no ML-DSA and an ECDSA certificate not), with the root's
test of a missing operations certificate; `http.header_bytes` and
`uploads.writing_max` as settings, with the root handing
`http.header_line_bytes` to `Files` and `Uploads` (`af57ba9`). Left, in
order:

- `stand_down`, the operator's
  command for a dead member, showing which members have not done it;
- `build/try-node.sh <aonbharrd> <scratch directory>` drives one member with
  `curl`; the README and `LLMS.yaml` (the post-quantum line, "no listener
  serves files", "not used yet", "does not start yet") are corrected by it;
- the classical certificate settings (Dannan `aa420c14`, the WebPKI ECDSA
  relaxation): not in Dannan 0.15.0, so they wait for the Dannan that
  carries them.

`feature/single-page-app` is merged in again whenever it moves.

Dannan 0.16.0 also carries a public helper that logs an exception escaping
an `io.run()` thread before terminate: take it up with the move to 0.16.0
(the coordinator, 2026-12-13).

**Waits on Dannan 0.16.0, outside 0.1.0** (settled 2026-12-13): browsers
(the dual listener, dannan-ca certificates), the admin kit's credential
check, CORS on every API (Dannan's HTTP core; nothing written here), and D14
(`feature/one-client-bound`, left alone; law 2, P3.6: one address can hold
all 256 exchanges). Tir Admin is told when the listeners are merged and
packaged; `admin-api.md` is settled with it directly. The admin kit is parked at
Dannan `f785470b` (`feature/admin-kit`), behind option A (a large value
sent again) and register forwarding, all in 0.16.0; the coordinator says
when it lands, and the API refuses everyone until then (2026-12-14).

**Before live, not for the trial** (agreed with the coordinator): a key
withdrawn while an upload runs (checked at the request's head only), to be
settled with the shut-off; shutting a tenant off (a state in the record, not
a removal; allowed with a member down, naming who confirmed; a member back
from a cut reads the current record before serving the tenant again; while
off nothing of the tenant's is answered or cached); an upload's 201 resting
on one node (G9; P3.3 waits on it); the access log (D13).

**Capability gaps** (the audit, sent to the coordinator 2026-12-13; the
reference is a static origin and cache as capable as nginx, RFC 9110 and
9111):

- Waiting on Dagda (sent by the coordinator): the largest file is one extent, upload and serving (G1); a
  download holds its whole object in memory (G2, with Dannan's D3); at most
  4 uploads written at once per node, as a put takes the whole object; a
  tenant added or changed only with every member up (G3, G9); a new tenant's
  first count can restart under steady writes (a hold on a head); the tenant
  record bounded by the 64 KiB register value; a path bounded by the tree
  key's 8192 bytes.
- Waiting on Dannan (sent by the coordinator): whole entries only, with no ranges or conditionals (D1 to D3); no
  HTTP/2 (D8) or content coding; no access log (D13); browsers and D14 on
  0.16.0.
- Ours: `uploads.writing_max` and `http.header_bytes` are settings
  (`http.header_bytes` goes with Dannan 0.16.0).
- Dagda's, passed to dagda-ee by the coordinator: a path is a tree key of at most
  8192 bytes (`key_max_bytes`), which caps the header-line setting for paths.
- The store needs its data directory to exist.

**Not proven**: a file replaced between the intake's last look and its
removal; the tests written with their code were not each watched failing.

**Later, on Dannan's notes**: bind the RFC 9110 tables to `Exchange::serve()`
and `evaluate()` when D3's design note fixes their signatures; D1's default
bound is 64 where 16 was asked, and Aonbharr passes 16 itself.

**Standing.**

- The cluster: any free node, never a preferred one; `-j` at most 2 (Tir ML
  keeps one core on each), nice 19, claim each step and release it.
  `build/remote.sh` exits 0 on a failed build: read the log's `PASSED` line.
  The hosted x86-64 release job's first result is read after the push that
  carries it.
- `LLMS.yaml` changes in the same commit as what it describes, and before
  every release is read whole against the code, corrected and checked
  (`checker/check.py`, from `build/llms-venv`; the order is
  `/Users/tom/devroot/lir-develop-cluster/build/llms-yaml-order.md`). Open
  in it: `manifest` links for the siblings once live, and
  `checked_against`, `distribution` and `project.version` with the first
  release; the fuzz targets' kind `fuzzing` if the schema has it.
- Dependencies are linked at the pins by `find_package`, never copied;
  `tools/ci.sh stack` installs them.
- The dashboard is a Tir Admin plugin that also runs standalone; the
  specification still names `@lugh/admin-ui`. L1 (`lugh-dev` 0.8.0,
  `PathGrants`) is Step 4's, with sign-in; the upload keys stay until then.
- Everything on GitHub is on the forge too; branches completely merged are
  removed from both after a check that their content is in `develop`.
  `github-pull/2` is on the forge only; the dependabot branch is kept.

**Held:** the local record commit "Record the admin API in the root and
Dagda's pair" names a fault in released Dagda 0.8.5's lease, and is not
pushed until the coordinator relays the maintainer's word. Push it as it
is on yes; on no, reword it to "a fault sent to dagda-ee".

**Open with Tom**: nothing.

## Open items

| Owner | Items | Waits on |
|---|---|---|
| Dannan | D14 in 0.16.0 (the coordinator, 2026-12-11); D11, D3, D2, D1, D5, D7, D4, D6, D10, D9, then D8 (nghttp2, approved), in that order; D12 beside D1 to D3, subject to Tom's word there; D13 (a record of each exchange) recorded behind the D-list, subject to Tom's word there | 0.15.0 (crypto ports), first in the cluster queue. 0.16.0 does packaging first, then the D-list in order, each with a design note first (Dannan, 2026-12-07). D11 (a MemoryOwner range beside Dagda's 257-271 and Ilmarinen's from 272, and message types from 512) rides in 0.15.0 if ready, otherwise 0.16.0. D6 covers the pull-through's streamed client. D3: a read answers `contract::Outcome<Bytes>`, empty piece the end; FileSource over `storage::FileSystem`. D4 after the Suite feeds listeners; D9 proof first. Takes the RFC 9110 tables as D1-D3 acceptance cases. |
| Dagda | The staged hold's shape (G7), a typed reason for an unfinished commit (G8) and a commit that waits for a number of holders (G9, which P3.3 waits on; Dagda puts it to Tom with 0.8.4's report), none with a release yet; G6 first, then G1+G2 (design to Tom), G5, G3 (contract change to Tom); sanitized `libdagda-asan-dev` and `libdagda-tsan-dev` (`/opt/dagda/{asan,tsan}`, arm64) with Dagda's first release on Dannan 0.16.0, which carries Dannan's sanitized debs (Dagda, 2026-12-07) | The G items come after 0.9.0, the v20 cut, retirement, the lease secret and 0.11.0 (the durable AcceptorStore); their release number is set when cut, and Dagda says then (Dagda, 2026-12-07). |
| Manannan | M1 (design first), then M3, then M2 (Tom's order, relayed 2026-12-07) | 0.6.0 (P0). Proving M3 by a real certificate needs a delegated test zone and Tom's go. |
| Lugh | L1 (path scopes beside `TopicGrants` in `client/scopes.h`), L2 (DPoP verifier in `lugh_client`, injected jti store and clock) | L1 is out, in `lugh-dev` 0.8.0 (Dannan 0.14.1 only); `may()` is the same rule as `scope_covers`, and Lugh's tools write normal-form prefixes. L2 after Lugh's P0. Lugh reports each landing. |
| Macha | Range parser and extent cutting move down | Its first minor after D1, D7 or G1 is tagged. |
| Ilmarinen | LFS onto G1, G2, D1, D3 | Those landing. Its G1 additions (refuse after the last byte, never buffer the object) passed to Dagda. |

## Decisions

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
  ask): `durable` by default, never below `replicated`; only the names
  registers wait for Dagda's majority.
- **A directory is sorted on another field by an index of Dagda's** (Tom,
  2026-12-14): not a scan of the whole directory per page, and not path
  order only. Asked of Dagda as G10; until it lands, a sort on any field
  but `path` is `400 invalid`. Filtering and `q` go on in path order, a
  bounded stretch per request, a page short or empty with `next` still
  given.
- **Every write acknowledged to a client waits for a majority** (the
  coordinator, 2026-12-14, on Dagda's finding): Dagda 0.9.0's
  `RegisterOptions::majority` on the names tree and the tenant registers;
  a commit short of it is not acknowledged.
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
  Dannan 0.16.0; 0.1.0 releases on Dannan 0.15.0 with the rest, once Dagda
  0.9.0 is out (later than first planned: its scope grew).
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
- **No version step without the coordinator's fresh yes** (the maintainer,
  through the coordinator, 2026-12-13): no tag, bump, release, package or
  announcement without asking first and a yes given when the work is done,
  planned releases included; a version due is put to the coordinator with
  what it carries and why it cannot be folded into a later one. Gates and
  test runs go on. This replaces the standing word to merge, tag and push a
  passing patch or minor release.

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

### Tom's answers of 2026-12-13

- **Security headers.** The ten named headers stay, each set or turned off
  per tenant, and a tenant may also add other response headers by name. A
  refusal list keeps out those that would break HTTP (framing, connection
  and caching fields the server owns). Why: "configurable per tenant" meant
  more than values. Designed and tested first, its own commit, after the add.
- **One Macha node, by hand, without asking again**, as soon as the
  listeners pass their gate on Dannan 0.15.0; Tom is told the node and how
  to reach it. Nothing packaged; the admin API refuses every request until
  the 0.16.0 kit.
- **The slow lease test is mended before the add is committed.** Done:
  the fixture sets Dagda's own lease term (`LeaseOptions::absence`) to a
  minute; nothing was asked of Dagda. Why: time is stepped, never slept,
  and an 11-minute case taxes every suite run.
- **Pushing.** Once the full suite passes, merge into `develop` and push to
  GitHub and the forge alike. There is no forge hold: the coordinator,
  2026-12-13, said it had made it up and never had it from Tom; the forge is
  a carbon copy of everything.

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
- **First serving is on one Macha node; the listeners still wait** (Tom,
  directly, 2026-12-13, asked to see Aonbharr serving that day). He chose:
  one live Macha node rather than a trial on the build Pis first; no
  loopback listener ahead of the repin ("The listeners wait" stands);
  and the tenant change finished and committed before the serving work. So
  serving comes after the repin to Dannan 0.15.0 (Tom, 2026-12-13, "Serve
  on 0.15") and the listeners. Until
  there is a package it is a hand install on that node, with his yes in the
  installing session and the coordinator's rules (one node, a way back,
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
  for the trial; decided again before the console is live). `caught_up` alone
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
