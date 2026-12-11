# Aonbharr - Active Work

Last updated: 2026-12-11. `COMPLETED.md` is the record. The specification
is [`2026-12-06-spec.md`](2026-12-06-spec.md); the asks of the other
projects are [`2026-12-06-requests.md`](2026-12-06-requests.md).

## Resume here

**State.** Steps 0 and 1 are done. Of Step 2, done and gated (228 of 228,
2026-12-11): the path normaliser, the fuzz harness, the entry and tenant
record codecs, the host table, read plan and scope rule; the tenant loader,
the namespace, the command that adds a tenant and what takes its record up,
all wired into the root, with what they say on the node's Status; GET and
HEAD of a whole entry (`serve/files`), and uploads and deletes within one
extent (`serve/uploads`), which the root does not construct yet (Decisions,
"No listener until the root is complete"). Dannan 0.14.2 and Dagda 0.8.2 are
linked as installed packages. `build/remote.sh` exits 0 on a failed build:
read the log's `PASSED` line.

Tom, directly (2026-12-10): carry on autonomously, commit and push as
necessary, and ask him interactively.

Tom, through the coordinator (2026-12-07): Tir ML keeps 1 core on
every node; everyone else sizes `-j` to 2 or waits in the queue, with
Dannan, Ilmarinen, Dagda and Manannan first.

**In hand: the root whole** (the namespace note's "Operating"), tests first,
red before green. Its parts are in and gated: the check `aonbharr.paths`,
the listing and the OpenAPI document (`serve/paths_api`), the spool's opener
(`serve/spool_opener`), the settings of the operations listener and the
spool, and the drain (`serve/drain`), which nothing in `aonbharrd` uses on
`develop` yet.

- Next, in order:
  1. The root whole: Files, Uploads, PathsApi, the two servers and their
     listeners, `aonbharr.serve`, the drain. **Waits for Dannan 0.15.0**
     (Decisions, "The listeners wait"). It is written, on the branch
     `feature/listeners`, where 5 tests of 230 fail on 0.14.1 (its commit
     names them); it is merged only once they pass, and none is switched off.
     The drain it needs is on `develop`. Once 0.15.0 is linked:
     - bring the branch to 0.15.0's `TlsTuning`, whose lists are required and
       come from the suite;
     - the handshake tests pass (`node_listeners_test.cpp`: the client with
       the group and ML-DSA-65 served; X25519 alone, TLS 1.2 and no ML-DSA
       not), and the root's test of a missing operations certificate;
     - an ECDSA certificate starts and then serves no one: refuse it at the
       start, if 0.15.0's rule for classical certificates does not already;
     - `build/try-node.sh <aonbharrd> <scratch directory>` on a node, which
       drives one member with `curl` (OpenSSL 3.5). The README and `LLMS.yaml`
       on the branch already say what that run has to prove: correct them by
       it before the branch is merged.
  2. **In hand, ahead of the listeners, on Dannan 0.14.2** (the coordinator,
     2026-12-11): what a single-page app needs (the namespace note, "A
     single-page app"). Tests first, in this order:
     - written on `feature/single-page-app`, neither compiled nor run, and not
       committed: the tenant record's format 2 with its fuzz seeds
       (`names/tenant`); the fallback (`names/route`, `names/namespace`); the
       headers on every answer (`serve/request`'s `Reply`); Cache-Control on
       an upload (`serve/cache_control`, fuzz target `cache_control`), with the
       token and list helpers shared in `serve/field_text.h`; and their tests.
       A claim is queued for the first release build and suite. Commit once
       it passes, the four apart;
     - next, the change, tests first:
       - `names/tenant_change.{h,cpp}` and a fuzz target `tenant_change`:
         `TenantChange` (when it was left, each field optional, headers with
         an empty value to clear one), `encode`, `decode_tenant_change`,
         `applied(change, tenant)`, the names of its fields for the log, and
         the tenant a file name is a change for. Field codes: 1 fallback,
         2 its exceptions, 3 cache, 16 plus the header's code. `encode` finds
         what is past a bound by applying the change to a stand-in tenant; a
         change of nothing is refused;
       - `aonbharrd set-tenant`: `serve/new_tenant` leaves the file with
         `durable_create_file`, which refuses a name already there; settings
         named after the headers (`tenant.content_security_policy`), an empty
         one known from one not given by `Settings::find`; it refuses the
         settings it does not change (hosts, bounds, key) by name;
       - `names/tenant_intake`: names sorted, so that a tenant is added before
         it is changed; after the converged head, `registers().get`, then
         `RegisterExpect::at` the version read; a conflict reads the head
         again. A space with no head yet answers `get` unfinished, which is no
         such tenant and not a failure. A file is removed only if it still
         holds the bytes applied (a test swaps it through a `FileSystem` that
         wraps the simulated disk); a file that differs is looked at again.
         It is given the wall clock, for the change's age;
     - the README, `LLMS.yaml`, and what the note lists for the guide.
     Dannan puts no bound of its own on a response head (0.14.2, read), so
     ours is the only one. Clearing the fallback clears its exceptions too, as a
     record may not have them alone.
     When built, the coordinator gets the test counts and the list of files.
     Its first user is the Tir Admin console: a trial on a throwaway cluster,
     then live on Tom's further word, which also needs Step 3's certificate
     for browsers, D14 and a Debian package.
  3. The access log, on D13.
- Law 2 (P3.6) in the suite: a slow reader and a large upload do not delay
  another client (`serve_fairness_test.cpp`). One address can hold all 256
  exchanges of the files server, and the next client is refused: proven, and
  placed in Dannan 0.16.0 (requests, D14). Needed before the first
  deployment. Its test fails until then, so it is on the branch
  `feature/one-client-bound`, not on `develop`. Many ranges wait on D1.
- A download holds its whole object, up to 16 MiB, until G2 (Decisions).
- The hosted clang job was red at least since `18811e9`; the mend is in and
  passes on neptune. Read the hosted run of its push once, when it has ended.
- The nodes have 0.14.1 installed, shared by every session. Until they are
  moved, a gate builds against 0.14.2 unpacked in our own directory:
  `build/stack-prefix.sh <host-address> 0.14.2` under a claim, then
  `AONBHARR_PREFIX=/home/tom/aonbharr/aonbharr/build/stack/usr
  build/remote.sh ...`, with `build-ci/release` removed first on a node last
  built without it.
- The store starts with its data directory absent, offline and degraded. The
  README says the directory has to exist; nothing more is planned.
- An upload's 201 can rest on an entry that one node alone holds (requests,
  G9). Dagda agrees and takes it to Tom; P3.3 waits on it.

basemind stays at 0.26.0 (the coordinator, 2026-12-10); until this session
is reopened only its command line works. If the session ends, so does any
wait for cores: check `claims_list`, then queue again in the background,
naming all four Pis.

**Step 2, but for the listeners, stays on Dannan 0.14.x** (the coordinator, 2026-12-11, correcting
the order of 2026-12-08). `libdagda-dev` 0.8.2 and `lugh-dev` 0.8.0 both
refuse Dannan 0.15, and Dagda's first release on it is 0.9.0, with no date
(Dagda, 2026-12-11). So the order is Dannan 0.15.0, Dagda 0.9.0, the Lugh
release on both, then our repin, fixing only what it breaks. Until then each
Dagda 0.8.x is taken as the coordinator says it is live. The
release gates of Ilmarinen, Lugh and Dagda go ahead in the cluster queue.

**Known of the Dannan 0.15.0 repin** (the coordinator, 2026-12-10).
`steady_time_source()`, `system_wall_clock()` and the defaults that used
them are gone (b4f9240): the root builds `SteadyTimeSource` and
`SystemWallClock` and hands them in, and an options clock left null
throws. A cleanly stopped peer reads whole, not minority (237b3f2).

**Dagda's collector** (Dagda and the coordinator, 2026-12-11). Three faults
can delete live data, the fixes going into 0.8.5. Two need an old object
named again without a fresh write, which Aonbharr never does (the namespace
note, "Upload"). The third is a store first written by Dagda 0.5.0, opened
by 0.8.1 or later: Aonbharr is deployed nowhere and its stores have all been
made fresh. Nothing here works round them.

**Found, for the Dannan 0.15.0 repin.** Aonbharr finds and links OpenSSL itself
(`find_package(OpenSSL 3)`, `OpenSSL::SSL` and `OpenSSL::Crypto` in
`aonbharr/CMakeLists.txt`), though no Aonbharr source includes OpenSSL:
all crypto goes through Dannan's ports (P0). Dannan's floor is now 3.5
(crypto-ports 5f3ee35, breaking), and it carries OpenSSL through
`find_dependency`. Drop Aonbharr's own lookup and link in the Dannan
0.15.0 repin, as part of what that repin needs.

**Next, in order.**

1. The root above, then the rest of Step 2's list below. Where a
   whole body needs D3's file or object source, that part waits for Dannan.
2. Bind the RFC 9110 tables to `Exchange::serve()` and `evaluate()` when
   Dannan's D3 design note fixes their signatures (Dannan says when).

**Standing: `LLMS.yaml` changes in the same commit as anything it
describes** (Tom, 2026-12-10, relayed by the coordinator). It is live on
`develop` (d80ca19), for what that branch held then. It refers to documents
and does not hold them; only what is built goes in; nothing private, and
`x-` on a field of our own. Open in it: `manifest` links for Dannan, Dagda and Manannan once theirs are live, and `checked_against`,
`distribution` and `project.version` (a quoted string, after `status`) with
the first release. With its next change: the fuzz targets' kind is
`fuzzing`, if the schema has it, not `tests`. With the listeners, in their
commit: the post-quantum line and "no listener serves files" under
constraints, the settings interface's "not used yet", and "does not start
yet" in the standards and components. The order is
`/Users/tom/devroot/lir-develop-cluster/build/llms-yaml-order.md`; the check
is `checker/check.py` of the LLMS.yaml repository, from `build/llms-venv`.
Its path goes to the coordinator before a tag, schema ideas to the
LLMS.yaml session by message.

**Standing: before every release, `LLMS.yaml`** (Tom, 2026-12-10, relayed
by the coordinator): "Before any release, LLMS.yaml MUST be updated and
rationalised." No tag is cut, a patch release's included, until the whole
file has been read against the code, documents and packages of that
release, corrected, cut of what repeats a document it could point to,
checked against the schema and committed. The release report says so, or
that it needed no change. No gate is rerun for it. It names another project
only if that project's repository is public.

**Dependencies linked, not copied** (Tom's order, 2026-12-07): the build
links `libdannan-dev` and `libdagda-dev` at the pins by `find_package`;
`tools/ci.sh stack` installs them, and the asan and tsan steps build
sanitized installs of the pinned tags into `build-ci/<step>-stack` until
Dannan's and Dagda's sanitized packages reach apt.

**From the dependency audit (2026-12-07).** The pin is Dagda 0.8.2
(0.8.1 was never packaged), which carries the register-space collector, a claim
taken before its commit surviving a pass included. Dagda's staged
hold has no release and no settled shape yet; the upload does not wait
for it, and wants it only to free what an abandoned upload wrote (G7). D1's default bound is
64 where 16 was asked: Aonbharr passes 16 itself and raises it at
D1's design note.

**CORS on every API** (Tom, 2026-12-11, through the coordinator: "It's not
just Lugh. Every API needs to do CORS"). Ours are `/api/v1/` and the uploads
on the files server. It is Dannan's HTTP core's, in 0.16.0; nothing is
written here. Each API requires its own scope in the token: the path scopes
cover uploads and the listing, and Step 4's management of tenants needs one
of its own, asked of Lugh with that step's design.

**The dashboard is a Tir Admin plugin** (Tom, the same day: "All agents with
suitable projects need to add plugin split and refactoring to their plan").
Step 4 builds it from the start as a plugin that also runs standalone, on
`tir-admin-ui` in place of `@lugh/admin-ui`: `../tir-admin/docs/plugins.md`
and `../tir-admin-ui/docs/using.md`. `CLAUDE.md` and the specification still
name `@lugh/admin-ui`; `CLAUDE.md` is Tom's to change.

**L1 is out**: `lugh-dev` 0.8.0 is on apt for arm64, with `PathGrants`. It is
Step 4's, with sign-in; the upload keys stay until then.

**Open with Tom**: nothing.

**Standing: the forge holds everything, and merged branches go** (Tom,
2026-12-10, relayed by the coordinator): "ALL commits that exist on
github.com must be backed up on git.tomcully.com (forge)", and branches
"completely merged" are removed from both servers. Part of every merge;
the steps are `/Users/tom/devroot/lir-develop-cluster/build/branches-order.md`.
Done 2026-12-10: nothing to delete; `dependabot/github_actions/actions/checkout-7`
(6a3c3cc, pull request 1, open) copied to the forge and kept.
Pull request 2's commit (9b75119, closed unmerged) is on the forge only, as
`github-pull/2`. A squash-merged branch goes once its content is checked to
be in `develop` (Tom: "Delete after a check"), as the steps say.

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
- **The security headers are a fixed list of ten, 8 KiB together**
  (2026-12-11, the coordinator agreeing): a free name could set Set-Cookie or
  Content-Length, and a proxy refuses a response head past its buffer.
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
- **arm64 only** (Tom, 2026-12-07): releases and hosted CI build for arm64
  alone; hosted CI stays (his answer: drop amd64, keep hosted CI), and
  the 0.2.0 package is `aonbharr` and its dbgsym for arm64.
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
