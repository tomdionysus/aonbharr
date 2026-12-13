# Aonbharr - Active Work

Last updated: 2026-12-13. `COMPLETED.md` is the record. The specification
is [`2026-12-06-spec.md`](2026-12-06-spec.md); the asks of the other
projects are [`2026-12-06-requests.md`](2026-12-06-requests.md).

## Resume here

**Resumed** (Tom, directly, 2026-12-13: carry on autonomously, commit and
push as required; serving today waits for Dannan 0.15.0). On
`feature/single-page-app`: the dashboard, the tenant pieces, the add and the
Dagda 0.8.5 repin are committed. `develop` is at `134c430`; the branch goes
to GitHub as a backup, and the forge hold stands.

In progress, in order:

1. **The add** (the coordinator's ruling: every member answers, the change
   lease first, an id never used again): code, tests and documents in the
   tree, formatted, `ci.sh check` 0; the held lease finding scrubbed from all
   outgoing text. `add3` (jupiter, `NamesTenantIntake*` once): 29 of 33. The
   four that fail wait on a change dagda-ee is making (theirs is the forced
   test): `ATenantIsNotAddedWhileItsNodeIsCutOff`,
   `AChangeIsMadeToWhatThePeersHold`,
   `AnIdRetiredWhileItsMemberWasDownIsNotAddedAgain`,
   `NamesTenantIntakeOfThree.AnAddIsNotSaidToBeMadeAfterASplitBeforeItsWrite`.
   Mended in `add3`: the cut-off case (the fixture now waits for the round's
   end, a debug line written once the lease's release is confirmed), and the
   slow lease case (the fixture sets Dagda's `LeaseOptions::absence` to 60 s
   through `SimStoreOptions::configure`: 661 s became 61.5 s).
   - Committed locally: `e874360` (x86-64 CI job), `c9de9f1` (the
     single-page app, the change and the add), `2b711ea` (Dagda 0.8.5).
   - Guards (jupiter, 2026-12-13, each out once and back in): all six
     turn their case red (lease, condition, second, rosters, add-condition,
     add-second); the tree is restored and rebuilt.
   - The coordinator accepts both fixture mends as setup, not masks: the
     round's end is a signal (the confirmed release), never a sleep, and the
     lease case still asserts the absence's effect at 60 s. The four stay red,
     never retried, never relaxed.
   - Tom (2026-12-13): `develop` waits for Dagda's mend; the branch alone is
     pushed to GitHub meanwhile, and work goes on on top of it. dagda-ee: the
     mend follows their restore guard, itself waiting on a ruling, so it is
     not close. When it lands: repin, the four once, the full gate, merge.
   - Our witness to name behind and unheard (`tenant_witness.cpp:104`) once
     Dagda answers.
2. **Dagda 0.8.5 repin** (`2b711ea`): CMake's EXACT pin and the README's apt
   line; hosted CI follows through `ci.sh stack`, each library beside its
   `-dev`. Dannan stays 0.14.2. The large-tenant count waits for a later Dagda.
3. **The dashboard**: Tir Admin mounted it in the console (headless Chromium,
   its content policy): right routes, bearer token, no errors. React Router is
   aliased to its production module in both builds (`vite.shared.ts`,
   `2870006`). The shared Overview replaces ours when
   tir-admin-ui tags it. Its tests, against a stand-in from its OpenAPI, are
   to come.
3a. **One repin, onto Dannan 0.16.0 and Dagda 0.9.0** (the coordinator,
   2026-12-13): every Dannan minor has its own SONAME, so nobody releases on
   0.15; the repin takes in the admin kit, the dual listener and dannan-ca
   listener certificates. Tom's answer (2026-12-13, "Wait for 0.16.0"): no
   listener code against 0.15, and no development Dagda build; the listeners,
   the admin API, loopback and the Macha install wait for Dannan 0.16.0 and
   Dagda 0.9.0. Serving on 0.14.2 is not taken either: it lacks `stand_down`,
   the coordinator's condition before live.
4. **Free header names per tenant**: committed on the branch (see
   COMPLETED.md). Then path put and the upload's second try, its
   own commit. Both on the branch until the merge.
   - `feature/single-page-app` is on GitHub and on the forge at `7b921ce`
     (the coordinator's slot; history scrubbed of held Dagda text first, code
     identical). The forge hold stands otherwise.
5. Dannan 0.15.0, then our repin, the listeners, the loopback plain-HTTP
   relaxation and the admin API behind a refuse-all credential check
   (Decisions, "The admin API is the common shape"). Then one Macha node by
   hand, with Tom's yes.

Tom, by interactive answers (2026-12-13):
- Security headers: keep the ten, and also let a tenant add other response
  headers by name, with a refusal list for those that would break HTTP.
  Designed and tested first; its own commit, after the add.
- The Macha node: yes, install by hand on one as soon as the listeners pass
  their gate, without asking again; tell him the node and how to reach it.
- The slow lease test: mended (see item 1).
- Pushing: merge into `develop` and push to GitHub once the full suite
  passes, then ask the coordinator for a forge slot. Until Dagda's mend, the
  branch alone goes to GitHub.
- The browser fallbacks (coordinator, 2026-12-13): word them as Tir Admin's
  `admin-api.md` does when it lands, and the listener follows that text.

Waiting on Dagda: the four cases' mend. On Dannan: 0.15.0. On the coordinator:
the forge slot.

**State.** Steps 0 and 1 are done. Of Step 2, done and gated (228 of 228,
2026-12-11): the path normaliser, the fuzz harness, the entry and tenant
record codecs, the host table, read plan and scope rule; the tenant loader,
the namespace, the command that adds a tenant and what takes its record up,
all wired into the root, with what they say on the node's Status; GET and
HEAD of a whole entry (`serve/files`), and uploads and deletes within one
extent (`serve/uploads`), which the root does not construct yet (Decisions,
"No listener until the root is complete"). Dannan 0.14.2 and Dagda 0.8.5 (on
`feature/single-page-app`; 0.8.2 on `develop`) are linked
as installed packages. `build/remote.sh` exits 0 on a failed build:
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
     - the loopback plain-HTTP listener (Decisions, "Plain HTTP on loopback
       is a named relaxation"): a setting that refuses it, a WARN on each start,
       and a refusal of any address that is not loopback; tests first;
     - `build/try-node.sh <aonbharrd> <scratch directory>` on a node, which
       drives one member with `curl` (OpenSSL 3.5). The README and `LLMS.yaml`
       on the branch already say what that run has to prove: correct them by
       it before the branch is merged.
  2. **In hand, ahead of the listeners, on Dannan 0.14.2** (the coordinator,
     2026-12-11): what a single-page app needs (the namespace note, "A
     single-page app"). Tests first, in this order:
     - built on `feature/single-page-app`, not committed: all of it, the
       README and `LLMS.yaml` (RFC 9111 added) included. The intake asks
       `caught_up(fresh)` before a change, and
       `AChangeIsMadeToWhatThePeersHold` passes (30 s: why is not looked at);
     - release suite on neptune (`spa-release`): 271 of 272. The failure,
       `AChangeAltersWhatItNamesAndNothingElse`, was timing in the test: it
       read node 1 before the new head had reached it. It now waits for node
       1 to be caught up, and passes;
     - **now**: the tenant change's rules (Decisions, "A change needs every
       member and a lease"; how it works: the namespace note, "Changing a
       tenant"). Compiled with the old intake; the new one is not yet:
       - in the tree: what a member says it holds and the pure judgement of
         the answers (`names/tenant_holding`), the part that asks and answers
         (`names/tenant_witness`, message type 1024, dropped when G9 comes),
         the base in a change (`names/tenant_change`), each with its test;
         the first and last with fuzz targets;
       - also in the tree since 2026-12-11, by `build/scratch/ask.py`: the
         intake on the witness, the root's wiring, the README, the command's
         message, and the intake's tests.
       The steps and where they stand are "Resume here", item 1. Still to
       do once the add's cases pass: each forced order once with its guard
       out (`build/scratch/guard.py <guard> out|in`), seen red: the lease
       (`AChangeWaitsForOneThatHasReadAndNotWritten`), the condition on the
       write (`AChangeHeldPastItsLeaseDoesNotUndoAnothers`), the second
       asking (`AChangeIsNotSaidToBeMadeUntilEveryMemberHoldsIt`), the
       rosters' comparison (`AChangeIsNotMadeWhileTheRostersDiffer`), the
       add's condition (`AnAddHeldPastItsLeaseDoesNotUndoAnothers`) and its
       second asking (`AnAddIsNotSaidToBeMadeAfterASplitBeforeItsWrite`);
       `ChangesAtOnceOnTwoNodesAreBothMade` stays and says it forces
       nothing. Then the results and the list of files to the coordinator;
     - found by reading, not yet shown by a test: `Namespace::write` decides
       on a read whether a put takes a place under `entries_max`, and commits
       with no condition, so a delete between the two lets a tenant pass its
       bound by one and gives 200 for 201. The
       put names the version read, and a conflict reads again, a bounded
       number of times, then 503 with nothing written; a commit tried again
       (`serve/uploads.cpp`) carries the first try's condition and on a
       conflict writes nothing: success only if the record found is this
       upload's own (by what identifies it, not by equal content), else 503,
       with a test of each, and one of a DELETE between the tries.
       How, settled by reading 2026-12-11, nothing written yet:
       - an unfinished commit carries no version (`Registers::commit` fills
         `written` only when finished), and no field of an entry identifies
         an upload. So **the entry goes to format 2**: format 1 and the
         upload's id, 16 random bytes (`dannan::identity::random_bytes`, in
         `dannan/identity/crypto.h`, handed to `Uploads` as a function), all
         zeros refused. No entry exists outside the tests. Touches
         `names/entry.{h,cpp}`, its test and fuzz seed, the fixture's
         `entry()`, and the namespace note ("The entry, format 1", and "The
         entry stays at format 1"). Tell the coordinator with the results;
       - `PathWrite` gives back the base its commit was conditioned on (the
         version read, or that nothing had been written; and whether it was
         live), and `put` takes one. `write` reads, and on a conflict reads
         again, at most 3 times in all, then unavailable. With a base given:
         the record's upload id is ours, committed, at the version found,
         `replaced` by the base; else the version is not the base's,
         unavailable with nothing written. Own record is judged before the
         bound on paths;
       - `RegisterExpect::absent()` also passes over a tombstone, so with a
         base of nothing a tombstone found by the read is a DELETE come
         between, and a conflict. The read is enough: Dagda runs a space's
         work on one thread and starts nothing whose deadline has answered,
         so once the second try has read, the first has landed or never will;
       - corrected while writing: a register read answers from the view the
         last head read left, a commit is judged on the head. So a conflict
         is judged on the register the commit reports (`found`), and a put
         with a base reads the head (`local`) before its path;
       - tests force it without a race: at the namespace, `put` again with
         the first put's base (own found; another's found; a DELETE between,
         over a path that existed and one that did not); a commit that does
         not finish is had by holding the space's thread with a job given to
         `node.spaces()->submit` (`dagda/heads/spaces.h`; check that the
         fixture reaches it).
       `names/namespace.cpp` `write` and `commit`, `serve/uploads.cpp`
       `was_written` and `was_committed`.
       Written in `build/scratch/path/`, a copy of the files it touches, until
       the tenant runs are done (each run syncs the tree); read through once
       2026-12-11, never compiled. There so far: `names/entry.{h,cpp}`,
       `names/namespace.{h,cpp}`, `serve/uploads.{h,cpp}`. Left, in order:
       - (found and mended in the copy: `Registers::get` hides a tombstone, so
         a DELETE between the tries would have read as "never written"; the
         put reads with `get_register`. Its test is the DELETE case over a
         path that did not exist before, seen red with `get`);
       - the root builds no `Uploads` on `develop`, so its random source goes
         in with `feature/listeners`: `dannan::identity::random_bytes(16)`;
       - written in the copy 2026-12-11, not compiled: the entry's tests and
         seed at format 2; the fixtures (an upload id for each entry and each
         upload; `ToldTime`, a clock of the namespace's that tells a test of
         each reading; `queue`, which hands the store another's write without
         waiting); the namespace's tests (a put made again: its own record,
         another's, a DELETE come between, its base; a write or a DELETE
         between a put's read and its commit); the upload's three cases, the
         spaces' thread held from the third reading, which is the commit's;
       - to bring it into the tree: copy `build/scratch/path/aonbharr` over
         `aonbharr` once the tenant change is committed, checking first that
         `names/namespace.*`, `serve/uploads.*` and the fixtures have not
         changed since; `ci.sh check`; `build/part.sh` with
         `NamesNamespace*:NamesEntry*:ServeUploads*:FuzzSmoke*`. Then red once
         each: `get` for `get_register`, `expect` left out in `put_over`,
         `upload->base` not carried;
       - the note's changes are a script, as the tenant change's documents
         go into the same file first: `python3 build/scratch/path-docs.py .`,
         tried on a copy after `add.py docs`. `LLMS.yaml` says nothing of it.
       Agreed with the coordinator; its own commit,
       after the tenant change;
     - before live, not for the trial (agreed with the coordinator):
       - a key withdrawn while an upload runs does not stop that upload: the
         key is checked at the request's head only. To be settled with the
         shut-off;
       - shutting a tenant off, which no command does today. Off is a state in
         the record, not a removal; allowed with a member down, naming who
         confirmed and who may still serve it; a member back from being cut
         off reads the current record before it serves the tenant again, if
         it reaches a majority (else a stated limit); on again is an ordinary
         change; while off the answer carries nothing of the tenant's and is
         not cached;
       - the operator's command for a dead member, on Dannan 0.15.0's
         `stand_down`. `retire` in 0.14.2 acts only on the node it is called
         on, as the agreed roster is each node's own, and a retired node that
         starts again is a member again under its id. `stand_down` is local
         too, so the command shows which members have not done it yet;
     - this gate also runs the suite once built with `-fsigned-char`;
     - then the release and clang steps, `ci.sh check`, the commits (tenant
       record, fallback, headers, Cache-Control, the change, the documents),
       the merge into `develop`, the push to `origin`. **Nothing to the forge**
       until the coordinator says its live swap is finished; then push there.
     - Not proven: a file replaced between the intake's last look and its removal;
       the tests of the parts written together with their code were not each
       watched failing.
     Dannan puts no bound of its own on a response head (0.14.2, read), so
     ours is the only one. Clearing the fallback clears its exceptions too, as a
     record may not have them alone.
     When built, the coordinator gets the test counts, the list of files, the
     answers on majority and on two changes at once, and the failing test's
     cause.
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
- A new tenant's first count of its paths may not end while the tenant is
  written to steadily: it starts again at the newer head. Nothing is built
  round it. Its mend is a later Dagda's (a hold on a head that each
  page renews), tested there with a tenant large enough to be cut several
  times. To measure when cores are free: how many paths a first count gets
  through in the time 256 history records take at a steady write rate. The
  number goes into the limit in the README.
- Any free node, never a preferred one (Tom, through the coordinator,
  2026-12-13), built cold where its tree is new; missing `-dev` packages are
  installed by us. Jupiter has Dannan 0.14.2 and Dagda 0.8.5 installed;
  neptune has Node for the dashboard.
- The hosted x86-64 release job is in `ci.yml` (develop and main, beside the
  arm64 ones): `char` is signed there, and our pins are on apt for amd64. Its
  first result is read after the push that carries it. Our own code was read
  for a plain `char` compared or used as an unsigned byte: none.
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

**From the dependency audit (2026-12-07).** The pin was Dagda 0.8.2
(0.8.1 was never packaged; 0.8.5 is being taken now), which carries the register-space collector, a claim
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
and `../tir-admin-ui/docs/using.md`. `CLAUDE.md` was changed to match with
Tom's yes (2026-12-13); the specification still names `@lugh/admin-ui`.

**L1 is out**: `lugh-dev` 0.8.0 is on apt for arm64, with `PathGrants`. It is
Step 4's, with sign-in; the upload keys stay until then.

**Open with Tom**: nothing (his answers of 2026-12-13 are under Decisions).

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

- **Serving waits for Dannan 0.16.0 and Dagda 0.9.0** (Tom, 2026-12-13,
  choosing it over a development Dagda on 0.15): one repin, as the
  coordinator plans, and no listener written against a Dannan nobody
  releases on.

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
  GitHub; then ask the coordinator for a forge slot.

### The admin API is the common shape (2026-12-13)

Tom's rulings, through the coordinator: every Tir service serves one admin
API shape (`../tir-admin/docs/admin-api.md`, normative) and its plugin is
built on `tir-admin-ui` at the console's tag; auth is always a plugin, Lugh
only one of them, so Aonbharr runs on Dannan's minimal token adapter without
Lugh. Why: one console draws every service alike, and no service needs a
Lugh deploy. Until Dannan 0.16.0's kit, the root wires only a check that
refuses every request; the scope-granting fake is in tests; nothing with these
routes is packaged or deployed before the kit.

- **The Tir Admin plugin now, read and write** (Tom, directly, 2026-12-13).
  Built while cores are awaited, the tenant change first. Scopes
  `aonbharr:read` and `aonbharr:admin` (read-only screens need the first,
  changes the second). CLAUDE.md names `tir-admin-ui`, by his yes.
- **First serving is on one Macha node; the listeners still wait** (Tom,
  directly, 2026-12-13, asked to see Aonbharr serving that day). He chose:
  one live Macha node rather than a trial on the build Pis first; no
  loopback listener ahead of Dannan 0.15.0 ("The listeners wait" stands);
  and the tenant change finished and committed before the serving work. So
  serving comes after Dannan 0.15.0 ships, our repin and the listeners. Until
  there is a package it is a hand install on that node, with his yes in the
  installing session and the coordinator's rules (one node, a way back,
  nothing that restarts Mimir).
- **Plain HTTP on loopback is a named relaxation** (Tom, directly,
  2026-12-13). A listener bound to loopback behind the node's own TLS front
  (HAProxy, which holds 443) may serve plain HTTP. Like every relaxation it is
  logged WARN on each start, and a setting refuses it. A listener on any other
  address stays post-quantum TLS only. It is built with the listeners on Dannan
  0.15.0, not before. Until then the console's files are returned by HAProxy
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
