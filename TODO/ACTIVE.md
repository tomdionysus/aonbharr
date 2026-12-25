# Aonbharr - Active Work

Last updated: 2026-12-25. `COMPLETED.md` is the record. The history was
rewritten on 2026-12-14 to Tom's address (`COMPLETED.md`); commit ids here
are the new ones, and `build/before-author-fix.bundle` keeps the old. The specification
is [`2026-12-06-spec.md`](2026-12-06-spec.md); the asks of the other
projects are [`2026-12-06-requests.md`](2026-12-06-requests.md).

## Resume here

Tom, directly (2026-12-13): carry on autonomously, commit and push as
required, ask interactively. No sibling has released since 2026-12-14 (Dannan
0.15.0, Dagda 0.8.6, tir-admin-ui 0.1.7). The last handoff is at the top of
`COMPLETED.md`. `develop` waits for the Dagda release that carries
`RegisterOptions::majority` before the merge (Tom: "Wait for Dagda").
All four feature branches are pushed to both remotes. No claim is held.

**In hand: the console trial** (Tom's wish, relayed by the coordinator,
2026-12-25): three members on three build Pis serve the Tir Admin console with
Lugh's sign-on and the service plugins, that evening or the next day, as Tom
chooses. Untagged, in private prefixes, nothing live; nothing from it is merged,
packaged or deployed. Tir Admin runs the trial; we report to it and the
coordinator. In order:

1. Lugh's admin verifier is in `feature/admin-kit` and its named tests pass
   (2026-12-25, `COMPLETED.md`).
2. The set: Dannan `c5f15a453`, Dagda `trial-160` (Louhi's private merge), Lugh
   `d71d9ad`, one prefix for every service, `/root/louhi-work/stack-160/root/usr`,
   Louhi's and read only, alike on all four Pis: libdannan 0.16.0, libdagda 0.8.6.
   We make no copy of our own (the coordinator), and never run Louhi's script on it.
   Our binary is `/home/tom/aonbharr/trial/bin/aonbharrd` on neptune.
3. Three members with Tir Admin, one each on mars, saturn and neptune (mars for
   jupiter, which went down twice; it stays on mars even if jupiter is back). It has
   answered (2026-12-25): its HAProxy ends TLS on each Pi and our listeners serve
   plain HTTP on loopback, files on 18473 and operations on 18474, and
   our members speak to one another on TCP 18452; one issuer and
   one console origin, both on port 18443; the issuer's certificate and its CA
   are ML-DSA-65 on an X25519MLKEM768 listener, so both relaxations stay
   refused. It uploads:
   the tenant falls back to `/index.html` except under `/assets/` and for
   `/config.json`, and carries its security headers; the upload key stays in a
   0600 file on one Pi and only the path is sent. We send the commit, the binary's
   path and sha256 and the start command.

   The layout, the names, the CA and the Content-Security-Policy are settled
   (2026-12-25; kept in the ignored `build/live/trial-facts.md`). The tenant is
   set while all three members are up, and one member at a time is stopped only on
   our word.

   At the first start, tell Tir Admin whether the member fetched Lugh's keys.

   Lugh has registered the API with prefix `aonbharr` and both scopes, granted to
   the operators' group and the console's client (2026-12-25, by its set-up script).
   Mars has the prefix, the issuer's CA and the proxy (2026-12-25).

   Running since 2026-12-25 21:32Z (light claims, plain processes, a reboot does not
   bring them back; `/home/tom/aonbharr/trial/member.sh start|stop|status` on each
   Pi). All three are ready, have read Lugh's keys over the post-quantum front with
   both relaxations refused, and hold the console's tenant; a file put on one was
   read on all.

   Now, in order:
   - **The unfounded cluster: traced; no member is added, removed or stopped until it
     is settled** (the coordinator agrees; Tir Admin is told). Dannan 0.16.0 founds in
     two steps: the cluster (`Context::founding().found()`), then the roster, by each
     node's own driver. Nobody in the stack calls the first, so the driver and the
     served gate fail and log at INFO each second. Dannan answers: the lines are mended
     in its 0.16.0 (`feature/unfounded-quiet`: the driver and the gate wait for the
     founding itself, and each line is said once per reason); `members()` stays the
     0.15 roster at founding. **Tom's ruling (relayed by Dannan, 2026-12-25): the host
     decides who founds; Dannan does not found by itself.** Dagda's recommendation
     fits it: one explicit `found()` from any one node, naming the whole set, only when
     every node lists all the others active, never on a timer. We add no call now;
     whether `aonbharrd` gets such an act of the operator's is to be settled with the
     coordinator when we pin Dannan 0.16.0. Nothing we store appears to pass through
     Dannan's agreement. Dagda has answered (2026-12-25): nothing we use
     needs the founding. The coordinator keeps both holds, no `found()` and no change of
     membership, until Tom rules; a change that cannot be avoided goes to it first.
   - The console is uploaded (15 files) and read through all three; the fallback holds
     for `%2F`, trailing dot, `~.` and `%2E%2E` paths, directly and through the front;
     our API's host answers there. The first upload carried no `Content-Type`, so
     every file was `application/octet-stream` and Tom's browser could not open it;
     right on all three since (six paths checked). Tir Admin
     signed on with a real Lugh token holding both scopes (21:47Z, headless Chromium,
     through mars's member): Overview, Tenants, Members, Peers, Partition and Clock
     opened with no refused request and no browser error, a reload at a deep address
     came back to it, and Members showed 3 of 3 reachable. No change was tried.
   - For after the trial: "You" shows the subject twice when the token has no
     name; it is the library's (`tir-admin-ui`, `Overview.tsx`), and Tir Admin is told.
   - Found by it, for after the trial: an upload with no `Content-Type` is stored as
     `application/octet-stream` without a word, where nginx goes by the extension
     (`serve/uploads.cpp`; the capability principle: a table, the operator's to change).
     And our ETag is the content's hash alone: once conditionals are bound, a file put
     again with another type would answer 304 and leave a browser the old type
     (RFC 9110 8.8.1), so the tag must change with the type before D2 is bound.
   - After the trial: stop the members, remove `/home/tom/aonbharr/trial` on all three,
     release the claims named `member`.
4. Owed on the verifier before `feature/admin-kit` merges (the coordinator's
   condition too), in the next claimed build, with the whole suite on the tagged pins:
   - five cases passed on the old code too and are to be seen red once against a
     deliberate break, reported by name: `NoRsaIsOffered`, `RefusedGroupsAreNotOffered`, the two over
     HTTPS and `AdminApi.LughsTokensAreTakenBesideTheConfiguredOnes`;
   - the two over HTTPS and that last one each take 5.0 s. Not name lookup, not
     `RelyingParty` (the last makes none) and not making an ES256 key (a daemon case
     makes one in 110 ms). Those three are the only cases of that run with a Dannan
     HTTP server in the test, so look at its stop: `ListenerConfig::stop_wait` is
     5000 ms, and `stop_accepting()` called from a thread outside the io context waits
     it out if nothing runs the context. Unproved: prove it, then mend the cause.
5. Lugh has mended its `RelyingParty`, which could be used after it was destroyed
   during a key fetch: `feature/admin-verifier` `902ce5f`, untagged, proved under
   ASan. The trial set has the client before it (`d71d9ad`), so the trial takes the
   risk, at a member's stop only; the first install waits for the mend. When the
   set moves to `902ce5f`, red first: the root gives the client its logger
   (`trusted.keys.logger.emplace(...)`, scope `aonbharr.issuers`) and the test of an
   issuer out of reach asks for the warning that names it. Until then a member does
   not log a failed key fetch; a token of the issuer's answered 503 tells it.

**After the trial, the admin page and plugin** (Decisions, "The shape of the admin
interface"): the four gaps listed there, in that order. Waiting on the library's tag
that has the shared host, and on Dannan 0.17.0.

**The first install waits for Dannan 0.17.0 and the library, with the dashboard
compliant** (Tom, 2026-12-25, relayed by the coordinator: "Hold the releases").
Nothing is installed before that. The daemon, the admin API and the verifier may
still merge into `develop` on Dannan 0.16.0 and Dagda 0.9.0; the dashboard, its CI
job, its packaging and the daemon's serving of it (`admin.web`,
`read_console_module`) stay out of that merge, on a branch of their own, until its
checks are green: the design lets an admin API merge only with no page, module or
manifest entry. Dagda's repin follows (the coordinator); no date.

**After the trial's build, on Dagda's repin** (green and pushed, 2026-12-25:
`feature/dannan-0160` `6c77b6dac`, on Dannan develop `2cede831`, keep-both in; a
branch, not a release): build `feature/admin-kit` there once in a private build, to
prove `test/fixtures/on_world.h` on `contract::Cancel`, with
`-Werror=return-type`, as a schedule's lambda that returns on one path only compiles
with a warning and crashes. Dagda posts the shared, read-only prefix on the claim
board: waiting on that. It lacks two of Dagda's commits our tenant loader needs,
`88cefefc3` and `5f0d17deb`, which come with 0.9.0: the loader's changes for a short
read and the named members wait for them, and a red in the loader's cases there is
read against those two first. Merging waits for the tags.

`set-tenant` takes hosts, bounds and the index since 2026-12-25, on
`feature/admin-kit`. It merges into `develop` only with `feature/keep-both`: a
change that names hosts would bring a retired tenant back, as the admin API's
PUT can on this branch today, and the check against it (`why_not_written`) is
there.

**Jobs on the build nodes** (the coordinator, 2026-12-24): the board clears a
claim five minutes after asking for it, and a session waiting on a job never
sees the question. So each job runs in the background under
`build/scratch/claimed.sh`, which reads the claim once a minute and stops the
job when it has gone or is asked for (exit 9). No job runs on cores that were
cleared. Two of our jobs on one machine are two claims, each with its own name.

Uploads write content at the tenant's durability and go on to the path's
commit when Dagda answers `met` and a majority of the set the evidence names
holds it. The default level is `replicated` since 2026-12-24, on
`feature/register-majority` (suite 414 of 416, the two red waiting on Dagda
0.9.0), merged into `feature/admin-kit` and `feature/keep-both`, both built
since.

`feature/listeners` builds against `build-dev/prefix/usr` on jupiter and
saturn (suite 399 of 399); leave that prefix for it. On that branch the
admin API answers everyone 401; the credential check is on `feature/admin-kit`
([`2026-12-14-admin-api.md`](2026-12-14-admin-api.md)).

**While a release is waited for** (Tom's yes, relayed by the coordinator,
2026-12-23): build and test against the upstream's develop in a private
prefix, on a feature branch; merge into our `develop` only after the
upstream's tag; package, release and deploy nothing on an untagged pin. An
integration fault goes to the upstream's session and the coordinator at once.

**Order of work** (Tom, 2026-12-23, relayed by the coordinator: "Your Tir
Admin plugin should be higher priority."; the reading is the coordinator's):
the majority run in hand first, since both of the next stand on it; then the
plugin's real API, on Dannan 0.16.0's admin kit, and serving the console;
then everything else that is not on the critical path.

**Majority registers, on `feature/register-majority`** (off
`feature/listeners`): done, committed and pushed to both remotes
(2026-12-24). 414 of 416 on Dagda
develop `cbe0fbf78` and Dannan 0.15.0 (`COMPLETED.md`), built on neptune (`majority-src`) in
`build-majority/release` from `/home/tom/aonbharr/build-cbe0fbf78/prefix/usr`,
which is on all four; Lir, Lugh, Louhi and the coordinator are told before it
changes. It reports 0.8.6, so `AONBHARR_DAGDA_VERSION` stays.

- Two cases stay red, never weakened, until 0.9.0 counts the agreed members
  and not those active now:
  `AMemberThatNoLongerSeesItsPeersStillCommitsNothing` and the last line of
  `AMemberRestartedAloneReadsWhatItHoldsAndCommitsNothing`. P3.3 and the
  public text say so in a sentence, to be taken out then.
- The coordinator agreed to the push with the two red and named here
  (2026-12-24). No merge into `develop` before Dagda's tag, and not until the
  suite is green on it.

**`storage.data.replicas`**, the copies kept of each file, is done and
committed there (2026-12-24, `COMPLETED.md`); Tir Admin has its answers. One
real member was driven over plain loopback with the console's shape by
`build/try-console.sh`.

**Next, in order:**

1. The admin kit, on `feature/admin-kit` (2026-12-24, off
   `feature/register-majority`; the findings are below):
   - done and committed (2026-12-24, `COMPLETED.md`): the kit's schemas, HEAD,
     `Code::internal()` and the two time settings. Two cases stay red until
     Dagda 0.9.0. The merge waits for Dannan's 0.16.0 and Dagda's tag on it.
     The whole suite runs once more, on the tagged pins, before any merge.
     The install plan's HAProxy part is held until the
     coordinator's round with Tom, as a file that lists every peer is a gap
     Tir Admin raised (2026-12-24); the trial on one member is done.
     Its whole suite ran on 2026-12-24 (mars): 432 of 434, the two red
     waiting on Dagda 0.9.0. The design as settled is in `COMPLETED.md`;
   - after a sync, touch every changed file on the node: rsync keeps times, so
     ninja can miss one;
   - the worker pool's schedule returns a cancel in 0.16.0
     (`contract::Schedule`, `contract::Cancel`; on Dannan's develop since
     2026-12-25, `92b859af`; Dagda's repin onto it is still to come). Only five
     places in our tests set one, and we have no `dannan::Time` of our own.
     All five take it from `test/fixtures/on_world.h`, written to fit the type
     of today and the new one. The coordinator says when a pair of Dannan and
     Dagda carries it; then it is built there once, and at the repin the
     fixture gives way to Dannan's own `World::schedule_cancel`;
   - Dannan's pin there is 0.16.0 (Dagda's stays 0.8.6). The build is on mars,
     in `/home/tom/aonbharr/admin-kit-src/build-kit2/release`, on the second
     shared pair `/root/dagda-0160b` (read, never changed);
   - the docs are in step (README, LLMS.yaml, the packaged configuration, the
     admin API's note).
2. The install plan: the coordinator accepted draft 3 on 2026-12-24
   (`build/live/install-plan.md`, private); its go-ahead is asked again on the
   day, with everything owed below done. Every member stays needed for a
   tenant's change there: a member cut off could bring a retired tenant back.
   It is Dannan 0.17.0, the Dagda release pinned to it, and our develop with the
   admin kit and a compliant dashboard merged (Tom, 2026-12-25). Owed before the
   install:
   - on build nodes, again on the tagged pair: the unit's first start, and
     four real members, their memory under the site's upload, which sets
     `cluster.memory_bytes`;
   - the cluster port forwarded at every site, which Tom will do. The nodes
     themselves filter nothing (read 2026-12-24).
3. On Dagda 0.9.0: the register rules Tom chose (Decisions), and the
   acknowledgement of a path's commit and a DELETE on the copies held. Dagda
   (2026-12-24): neither rule changes its design; keep-both is on its
   develop at `31dd64440` (2026-12-24), untagged. While a member cannot read keep-both, a
   space opens and its first commit is answered
   `RegisterEvidence::form_not_read`: a tenant write must take that as not
   made, and the tenants' space is founded once every member runs 0.9.0. Its
   contract is read on `feature/keep-both` (`833c0e0c2`, 2026-12-24), and what
   changes here is in the namespace note, "Two records for one tenant": tests
   first, on `feature/keep-both` off `feature/register-majority` (its worktree
   is `build/keep-both-tree`). It compiles since 2026-12-24, against Ath's
   private prefix `/home/tom/ath/next/prefix` (Dannan 0.15.0, Dagda
   `31dd64440`; on all four, read and never changed; Ath says before it
   replaces it), in `/home/tom/aonbharr/keep-both-src` on mars. Whole
   suite once: 438 of 440, the two cases that wait on 0.9.0 green there; the
   two red were the tests' own reads and are mended, the intake's 53 cases
   green (`COMPLETED.md`). The whole suite runs again on the tagged pins.
   A converged read of a space with no head is refused while a member cannot
   read the form: Dagda's fault to mend (its word, 2026-12-24), placed in 0.9.0
   by the coordinator. It will finish with no view only when every member of
   the roster has answered, those away included, as one that is away may have
   written alone. Our loader is left as it is: until its first load clients
   get 503 with Retry-After, where an empty set would answer 421 for every
   host, which we do not know to be true. So a new cluster's first load waits
   for every member to answer, or to leave the roster. To check at the repin:
   0.9.0 also marks a read short and names the members it did not hear; the
   loader and the witness must take the view of a short read when there is one.
   Also there, red first: with a member away and nothing written, the loader's
   reason names that member, from the read's structured evidence (the field
   Dagda's changelog NOTICE names), never by matching its reason text (the
   coordinator, 2026-12-24). The admin API's 503 and the status page give the
   loader's reason since `8b5e9e4`, on `feature/admin-kit`.
   `heads::RegisterStampAhead` and `form_not_read` need nothing here, by
   reading: both come back as a commit that wrote nothing, with the reason.
   Dagda's leases say how they settled from 0.9.0 (contract version 9, its develop
   `73c2c9e16`): `names/tenant_intake.cpp` goes by the outcome and needs nothing;
   after `may_land` it could ask `standing()` with the proposed lease, not retry.
   A refused path commit is still tried again, as the store refuses one whose
   object it does not find, and the retry writes the object first.
4. HAProxy 3.0.11 in front of one real member: done on neptune (2026-12-24,
   `COMPLETED.md`), as wanted but for D15 below. It ran the admin kit's build,
   not the one to be installed.

**With Dannan** (2026-12-24, D15 in the requests): its HTTP server closes at
once after an answer given before the body's end, and a client can see a reset
in place of our 401, 413 or 503. Behind HAProxy a refused 16 MB upload was a
502 once in two runs. Dannan confirms it by reading, not yet by a
test; not in 0.16.0, and it recommends 0.17.0 to Tom. No stopgap here.

**The admin API's error codes.** `timed_out` and `internal` are done and Tir
Admin is told (2026-12-24).
The shared table (`../tir-admin/docs/admin-api.md`, "Errors") has these
(agreed 2026-12-24, on its develop at `c0675aa`):

- 503 `short_of_majority`: the change is kept by fewer members than it needs and may
  take effect. For us, a tenant's write known to be held, once Dagda 0.9.0
  says how many hold it; its optional evidence is `held`, `needed` and
  `members`, the number `needed` is judged against;
- 503 `timed_out` also when the service does not know whether it was made;
- 409 `no_majority`: refused, made nowhere. Not ours today: "not every member
  answered and agreed" stays `unavailable`, as it needs every member.

**The console is the first site to serve**, on all four live Macha nodes, by
hand (Tom, directly, 2026-12-23; Decisions). It needs Dannan 0.17.0, the
Dagda release pinned to it, the library, and our full gate on them. HAProxy and
the site's files are Tir Admin's install plan, which goes to the coordinator
and then to Tom. The admin kit goes in with the first install. Before
the install:

- the first start under the systemd unit (`packaging/`, committed; its install
  tried in a DESTDIR on the cluster);
- take the exact CSP from Tir Admin's install plan once Tom has agreed it, not
  from here (the host name is chosen; it is in the session's memory, not here);
- one live node is at a remote site and may come and go; it was reached and
  read like the others on 2026-12-24;
- what a node serves without a majority is proved in the simulated cluster of
  three and told to Tir Admin (2026-12-24): it goes on serving what it holds,
  cut off or restarted alone; a file no member in reach holds is 503. With
  four members and four copies, one cut off serves every file, and an upload
  succeeds with one away and is 503 with two away (simulated, 2026-12-24);
- `storage.data.replicas` is 4 in the accepted plan, and 3 against 4 is with
  Tom (the coordinator asks him; 2026-12-24). A node fetches a file it does not
  hold from one that does, so 4 only serves a node cut off from every peer; at
  3 such a node answers 503 for the files it lacks, and a fifth node adds
  capacity. Ours recommends 3; the plan stays at 4 until he answers. Read at start: a later
  raise restarts the nodes one after another, and is judged only when all have
  it. While nodes differ, one at the lower value may drop a copy the others
  count: wasted transfer, no loss seen, untested (Dagda, 2026-12-24);
- how many may be away, told to Tom, who kept four (2026-12-24). From Dagda's
  answers (2026-12-24, read, not run): in 0.9.0 a register's majority is of the
  agreed members, dead and stood-down ones counted until retired, so a write
  needs 2 of 3 or 3 of 4, and either cluster takes writes with one member away
  and not with two; with 4 copies an upload's bytes need 3 of 4 too. A node
  still serves every file it holds, whoever is away;
- tenant changes keep the every-member rule for the live install (Decisions);
  on the 0.10.0 line, once Dagda's register majority counts the agreed
  members, they move to a majority of them, which reworks the intake and the
  witness. Keeping tenants' records under Dannan's Agreement is a design
  question the coordinator put on hold: not started;
- the install plan's rules: read-only checks first; one node at a time; an armed way back; a
  board note before each; no reboot; nothing that restarts Mimir; Lugh's
  package left alone; packages by name and version, simulated first; the four
  alike, so one pair of loopback ports free on all of them (8443, our
  operations default, is taken on at least one), read with `ss -ltn` then.

The CSP's shape (Tir Admin, 2026-12-24: through its gate and committed;
`'wasm-unsafe-eval'` may be added, not decided; the exact value depends on the
services registered):

    default-src 'none'; script-src 'self'; connect-src 'self' blob:; style-src 'self'; font-src 'self'; img-src 'self' data: blob:; media-src 'self' data: blob:; frame-src 'self' blob:; worker-src 'self' blob:; base-uri 'none'; form-action 'none'; frame-ancestors 'none'

Its settings (Tir Admin, 2026-12-23): fallback `/index.html`, excepted
`/assets/` and `/config.json`; Content-Security-Policy (about 550 characters, growing with each
service), `X-Content-Type-Options: nosniff`, `Referrer-Policy: no-referrer`,
no Permissions-Policy; `max-age=31536000, immutable` on `assets/`, `no-cache`
on `index.html`, `config.json` and `robots.txt`; 14 files, the largest 235,625
bytes; assets go up first, then `config.json`, then `index.html`. All of it
fits what is written.

**The Dannan 0.16.0 items, on `feature/admin-kit`.** Dagda's branch for it is
ready: `feature/dannan-0160` at `c32134309`, on Dannan `5ad4c7ea`, holding
everything in `cbe0fbf78`, majority included. Its whole suite is green there
(Dagda, 2026-12-24: 1652 of 1655, the known 3 skipped). It merges
into Dagda's `develop` only after Dannan tags 0.16.0, and ours waits for both.

- A Dannan-only prefix is on every Pi (the coordinator),
  `/root/dagda-0160/prefix/usr`, and Dagda on it beside it,
  `/root/dagda-0160/dagda-prefix/usr`, both read-only, so we build neither.
  Dagda says before either changes.
- Wire 4 alone: every node of a cluster stops and starts together.
- People sign in at the console through Lugh, whose verifier for the kit's
  port is written, on its `feature/admin-verifier` (`2c3dfcc`); it comes in
  `lugh-dev` with Lugh's release on 0.16.0. Until ours is wired to it (the
  trial, above) programs alone sign in, by the kit's `TokenVerifier`.
- What stays ours beside the kit, and why (read in its headers and `api.cpp`):
  the reading of If-Match, as `Call::if_match` wants the version now current
  and the intake compares with the record the members hold; both listings, as a
  list field holds one value and our tenants' `q` searches an array of hosts;
  Retry-After on our 503s.
- `openapi.json` stays the text the dashboard and the cases are checked
  against until the kit carries schemas (item 1 above).
- `aonbharr:admin` passes every route on Dannan's develop from `57a7fb25`,
  which the second pair carries.
- Then capacity and the classical certificate settings (`a3922312` is in `5ad4c7ea`).

**Dagda 0.10.0 carries the large-object lifecycle** (Tom, 2026-12-23,
relayed): one design for G1, G2, Mimir's large values and Ilmarinen's needs,
to Tom before code. Our current needs went to Dagda on 2026-12-23
(`2026-12-06-requests.md`, G1): the one change since G1 and G2 were sent is
that the specification's multipart upload (5.4) needs parts that outlive a
connection and a node, so Dagda's "no resumable uploads" does not fit us.
Draft 1 of the design was read and corrected the same day (G1, "Draft 1"); it
goes to the coordinator, then to Tom.

**A limit on tenants, from below** (Dagda, 2026-12-23): a node can exchange
about 29 head spaces, by Dannan's cap of 64 adverts. We open one paths space a
tenant and one for the tenants' records, so a cluster holds under 30 tenants,
where nginx has no such bound: a defect by the capability principle, mended
below us. On Dagda's 0.9.0 a space past the bound opens, commits and converges
by notice, and says so in `SpaceOpened::adverts_refused`, which the tenant
loader logs on `feature/keep-both`.
The aggregate advert that lifts the bound is the coordinator's to place with
Tom. The console alone is one tenant, so its install does not wait.

Next, in order:

1. the classical certificate settings, when a Dannan release carries
   `a3922312` (it was `aa420c14` before Dannan's history moved; on its
   develop, untagged);
2. `set-tenant` gaining hosts, bounds and index: in hand ("Resume here");
3. react-router 8, when `tir-admin-ui` allows it (its peer range is `^7.13`);
4. at the merge into `develop`: the dashboard job's first hosted run is read
   once and reported to the coordinator;
5. `LLMS.yaml` is brought current and rationalised before any release (Tom's
   standing order, relayed 2026-12-13).

Dannan's two-certificate listener landed on its develop (`aa420c14`, the
coordinator, 2026-12-13): `listen::CertificatePaths` gains `classical_chain`
and `classical_key` (ECDSA only), served only to clients that need it under
the relaxation `ClassicalTls::certificate`, counted in
`ListenerCounters::classical_certificates`; node settings
`<name>.tls.classical_certificate` and `.classical_key`. `feature/listeners`
designs against it. Dannan develop `44b496af` adds the HTTP handler guard (a
throwing handler logged ERROR, counted, 500 if nothing was answered) and
request heads of 64 KiB and 256 fields; `http.header_bytes` stays our
setting, with that default from 0.16.0. Dannan's D3 note (`a24b7c82`, body source,
`Exchange::serve`) is reviewed: four points sent to the coordinator
(2026-12-14): a status other than 200 for error pages and fallbacks, Vary and
Content-Encoding kept on 304, Retry-After on a source's 503, and a deadline
on a source read.

Waiting on Dagda, in its order (no dates; it reports each step):

1. a release with `RegisterOptions::majority` (on its develop) and the key
   bound lift (the coordinator says when);
2. G10, ordered reads over a space's values, after those;
3. Dagda 0.9.0 (DurableStore, wrap/2, post-quantum stage 1, owed-alone; on
   Dannan 0.16.0; one-way, as wrap/2 has no wrap/1 path and a node on 0.8.x
   cannot read what it wraps, so the move stops the whole cluster) and 0.10.0
   (the v20 layout, post-quantum stages 2 to 4; a second one-way move). The v20 prepare brings
   `register_migration_consumer(name)` and `migration_done(name)`; the
   namespace and tenant spaces are ours, and what it asks of us comes with
   its design, before it lands.

Then: the pin to Dagda 0.9.0 on Dannan 0.16.0, fixing only what it breaks;
the full gate (release and one `-fsigned-char` run), `ci.sh check`,
`LLMS.yaml` rationalised; the merge into `develop`, merged branches removed
from both remotes (`/Users/tom/devroot/lir-develop-cluster/build/branches-order.md`);
the four live Macha nodes by hand, telling Tom how to reach them; 0.1.0 only
with the coordinator's fresh yes, naming the functionality.

**The listeners** (`feature/listeners`) are done but for the classical
certificate settings above. `build/try-node.sh <aonbharrd> <scratch
directory>` drives one member with `curl`. `feature/single-page-app` is
merged in again whenever it moves.

From the coordinator on resuming (2026-12-22; Tom lifted the stop, tags and
releases still wait for his yes): Dannan 0.16.0 changes the bindings (D1
multipart takes an Entropy in `ServerOptions`; D2 `evaluate(request,
current, now)` with optional validators; D3 `ServeOptions::always` is an
`http::AnswerFields`); wire 4 registers message types by name as 64-bit
ids, withdrawing our numbered blocks (288-303, 864-895), and 0.16.0 is a
whole-cluster restart; Dagda's versions moved later that day (below); the
package's unit wants and is after `time-sync.target`.

Dagda's versions, by Tom's choices of 2026-12-22 (the coordinator): 0.9.0
is DurableStore on Dannan 0.16.0, with wrap/2, post-quantum stage 1 and
owed-alone, and one-way: a node on 0.8.x cannot read what 0.9.0 wraps, so the
move stops the whole cluster and cannot be undone (Dagda's correction, the
same day). The v20 layout and post-quantum stages 2 to 4 are 0.10.0, a second
one-way move. The key bound lift and `RegisterOptions::majority`
land in whichever release their branches merge in.

Dannan register forwarding is on its develop at `b5ea978a`, untagged, for
0.16.0 (the coordinator, 2026-12-14): `Registers::apply(RegisterOp)` forwards
set, clear, compare-and-set and forget from a node outside a slot's set; a
set, clear or forget that meets silence answers unknown, so a safe retry is a
compare-and-set; `agree::Unanswered` gains `refused` (an ABI change);
`transact` from outside a part's set is refused until 0.17.0. Take it up at
the next repin: check every switch over `Unanswered` and that no retry of an
unknown set is blind.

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

**For 0.2.0: closed prefixes** (asked by Tir Admin; the coordinator's ruling,
relayed by Tir Admin, 2026-12-24). Nothing of it is built until the first
install is out, and the design of the new tenant record format goes to the
coordinator before it is built. A tenant's rule of
prefix, audience and scope: a served path under it needs a Lugh token.
Judged before the lookup, so a missing path, a redirect and the fallback give
the same 401 as a wrong scope; served `no-store`. It needs Dannan 0.16.0's
`Verifier` port, Lugh's adapter for it and a new tenant record format, with a
planned step for live records. Moving tenant changes to a majority must settle
a cut-off member that still holds the old rule. Tir Admin's answers
(2026-12-24): the one path is `/config.json`; the audience is `tir-admin`,
not ours, so a second verifier, and a token's audience is a list that must
contain it, the scope `tir-admin:read` deciding; plain Bearer, no key
binding; 503 without Lugh's keys for a request with a token, its status and
body the same on every closed path, missing ones included, and 401 for one
without whatever the keys; no nonce and no header made for each answer; a
withdrawn sign-on good on a cut-off member until the token
expires is accepted. Until then a
private entry is 401 to everyone.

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
  (`http.header_bytes` takes Dannan 0.16.0's default).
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
  Lugh's develop (`04ec5b8`, unreleased, Lugh's word, 2026-12-24) grants
  `aonbharr:read`, `aonbharr:admin` and `aonbharr:<area>.write` to an API
  application registered with the scope prefix `aonbharr`; it refuses
  `aonbharr:<area>.read`. `aonbharr:read` alone gives no path access. Before
  that version `PathGrants::parse` reports the admin names as malformed, so
  sign-in takes it or a later one.
- Everything on GitHub is on the forge too; branches completely merged are
  removed from both after a check that their content is in `develop`.
  `github-pull/2` is on the forge only; the dependabot branch is kept.

**Open with Tom**: nothing now. Whether a tenant's add or change needs every
member is with the coordinator.

## Open items

| Owner | Items | Waits on |
|---|---|---|
| Dannan | D14 in 0.16.0 (the coordinator, 2026-12-11); D11, D3, D2, D1, D5, D7, D4, D6, D10, D9, then D8 (nghttp2, approved), in that order; D12 beside D1 to D3, subject to Tom's word there; D13 (a record of each exchange) recorded behind the D-list, subject to Tom's word there | 0.15.0 (crypto ports), first in the cluster queue. 0.16.0 does packaging first, then the D-list in order, each with a design note first (Dannan, 2026-12-07). D11 (a MemoryOwner range beside Dagda's 257-271 and Ilmarinen's from 272, and message types from 512) rides in 0.15.0 if ready, otherwise 0.16.0. D6 covers the pull-through's streamed client. D3: a read answers `contract::Outcome<Bytes>`, empty piece the end; FileSource over `storage::FileSystem`. D4 after the Suite feeds listeners; D9 proof first. Takes the RFC 9110 tables as D1-D3 acceptance cases. |
| Dagda | The staged hold's shape (G7), a typed reason for an unfinished commit (G8) and a commit that waits for a number of holders (G9, which P3.3 waits on; Dagda puts it to Tom with 0.8.4's report), none with a release yet; G6 first, then G1+G2 (design to Tom), G5, G3 (contract change to Tom); sanitized `libdagda-asan-dev` and `libdagda-tsan-dev` (`/opt/dagda/{asan,tsan}`, arm64) with Dagda's first release on Dannan 0.16.0, which carries Dannan's sanitized debs (Dagda, 2026-12-07) | The G items come after 0.9.0, the v20 cut (now 0.10.0), retirement, the lease secret and 0.11.0 (the durable AcceptorStore); their release number is set when cut, and Dagda says then (Dagda, 2026-12-07). |
| Manannan | M1 (design first), then M3, then M2 (Tom's order, relayed 2026-12-07) | 0.6.0 (P0). Proving M3 by a real certificate needs a delegated test zone and Tom's go. |
| Lugh | L1 (path scopes beside `TopicGrants` in `client/scopes.h`), L2 (DPoP verifier in `lugh_client`, injected jti store and clock) | L1 is out, in `lugh-dev` 0.8.0 (Dannan 0.14.1 only); `may()` is the same rule as `scope_covers`, and Lugh's tools write normal-form prefixes. L2 after Lugh's P0. Lugh reports each landing. |
| Macha | Range parser and extent cutting move down | Its first minor after D1, D7 or G1 is tagged. |
| Ilmarinen | LFS onto G1, G2, D1, D3 | Those landing. Its G1 additions (refuse after the last byte, never buffer the object) passed to Dagda. |

## Decisions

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
  Dannan 0.17.0.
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

**The first install waits for 0.17.0** (Tom, 2026-12-25, relayed: "Hold the
releases"), replacing the same day's plan for 0.16.0 with Dagda 0.9.0. Why: it is to
have the dashboard, and an admin page needs the shared design's checks, which need
Dannan 0.17.0 and the library. Its cost: nothing is served on the live nodes until
then. Merging into `develop` is not held by it.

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
