# Aonbharr - Completed Work

The record, newest first. `ACTIVE.md` is the plan.

## 2027-01-01: handoff, the administrators' route

- A tenant write that changes nothing says how many hold it (`8498282` red, `4faf3dd`, merged as
  `c4776b8`): 29 of 29 by name, the suite once 596 of 596, two disabled as before.
- The dashboard pinned to library 0.1.8 (`feature/if-held`, `0775d02`): gate once, tsc, 47 of 47,
  both builds. Its two owed breaks each failed once alone, as the plan records.
- Route written on feature/cluster-model (`7108d09`), warnings cleared (`7537712`). 410 and 501 are
  not in the contract's table, so the design was amended (`0f2e85e`), the expectations changed
  (`207858f`, red on the kit's refusal of the old statuses), the code followed (`68d7c18`): named 34 of
  34, the suite once 590 of 590 on buildc, release, GCC, -j1.
- The document's case (`29383ed`, red: routes missing), the document and routes from it (`9f8fc73`):
  named 68 of 68; the suite once 591 of 591 (two disabled, as before).
- The coordinator accepted the route with one fault: the document called the key the token's SHA-256.
  The document's case requires SHA3-256 (`f398f01`, seen red at both places), the document mended
  (`8f06795`): named 68 of 68; the suite's result on `9f8fc73` stands (the coordinator).
- The blackraven.co.nz page went to the coordinator and was accepted as the draft, with five changes
  made; a tenant's own 404 page is listed as a capability gap.
- Merged `feature/cluster-model` (`8f06795`) to `develop` as `af58dd8` on Tom's word; the merged tree
  equals the tested tip (develop's one commit, the workflows' checkout, was already on the branch).

## 2027-01-01: history rewritten, and the run on it

- Every branch's history was rewritten with git filter-repo, contents and messages alike:
  machine names, private addresses, home folder paths and the code-query tool's name.
  Force-pushed to GitHub with a lease on each old tip (Tom's yes; the coordinator's order).
  A fresh clone scans to zero. The before-rewrite bundle stays on this machine.
- The run on the rewritten `feature/cluster-model`, once: the named cases 205 of 205, the
  whole suite 574 of 575. The red, the intake's split case, is disabled with its cause
  (`a720d28`), and is carried over to `TenantWrites` before the intake goes (`9f669ae`).
- A use-after-free in a test helper, a range-for over a temporary's member, crashed the named
  run. Mended at its cause (`cd86e5e`).
- The administrators' route design, amended by the coordinator's answers (`8d8d152`).

## 2027-01-01: resumed in the coordinator's order

- The stand-down is lifted (Tom, directly). The coordinator's changes are in the plan: no
  mutation runs, GitHub only, the whole suite after the named cases.
- `e7f5200` is being built as written, on one claimed core, with `build/scratch/run8.sh`.
- `ServeUploads.ATenantOfTheOneNodeLevelIsAnsweredByAMemberAlone` is `DISABLED_`, unchanged,
  with its cause, Dagda G2 (`30b4ef3`).
- The administrators' admin route is designed, with no code (`a8ad360`,
  `TODO/2027-01-01-administrators-route.md`); three questions went to the coordinator.
- blackraven.co.nz was read publicly: three static pages on S3 and CloudFront, DNS at Route 53,
  Google Workspace mail with DMARC, and no SPF or DKIM. The facts went to the coordinator. It is
  to be served behind HAProxy as the console is, and nothing live changes before Tom's yes.

## 2026-12-31 to 2027-01-01: an audit of the stood-down session, and the code-query answers

Still stood down; no build, branch or push. An audit of the last session's work (its transcript and
every branch on both remotes) found nothing broken: no forced push or deleted ref, no attribution,
no private name in a pushed file, the live nodes only read, nothing written in a sibling tree. No
test was deleted: four were renamed (`86f082e`, `0c938cf`, `2fd8ce3`), two of them turned to a
ruling, and no branch's count fell. Two subjects run past 72 characters (`a7fb6ab`, `0a07d75`).
Answers on the code-query tool's plugins went to the coordinator and to that tool's session, and its
next release candidate was tested on our trees: three faults sent (a rename not followed by a definition's history, a test's full name
and a heading with a space not found).

## 2026-12-26: the claims, their keeper and the seed, seen red in part

On `feature/cluster-model` (`a3abe69`), buildc, one core, each broken build run once over its
named cases. Stopped after the third of five by Tom's order to stand down, so nothing here has
been seen green yet, and the breaks of the claims' release and of the seed's keeper have not run.

- `rule`: 3 passed, 6 failed, all in `NamesClaimRecord`: the five expected and
  `WhatAnEndedTenantStillHasIsFoundAndNothingElse`.
- `settling`: 23 passed, 14 failed: six of `NamesTenantClaiming`, five of
  `NodeAdministratorsSeed`, three of `NodeHeldAdministrators`.
- `keeper`: 2 passed, 8 failed: six of `NamesClaimKeeper` and the two cases of
  `TenantClaiming::look`.

## 2026-12-26: the dashboard on merged tenants

On `feature/if-held` (`6524678` to `807df02`), buildd, one core, with the library's untagged
`feature/one-look` (`55abb7b`) in a private copy: names and claims shown, a tenant ended after a
question, one that cannot be read whole, `If-Held` in place of `If-Match`, a short spread told.
Fifteen places broken: 32 passed, 15 failed; as written 47 of 47, with `tsc` and both builds. The
suite was 36 and has 11 new cases; none was dropped. Two of the new ones passed over the breaks and are
owed a break each (`ACTIVE.md`). `package.json` still names 0.1.7, on which the branch does not
type-check, so it waits for 0.1.8.

## 2026-12-26: the one-node level on the tenants' screens

On `feature/cluster-model` (`b15634c`), buildb, one core. The new case on the old screens: 12 passed,
1 failed, `offers every level of the contract, one copy included`. The dashboard's gate once: 36 of
36, with `tsc` and both builds. Not pushed before the claims' run is green.

## 2026-12-26: the operator's files, the short spread and the one-node level

On `feature/cluster-model` (`16878b0`, `74d0a65`, `4ee97a4`), buildc, one core, named cases
once, not pushed before the claims' run is green.

- The operator's files over merged tenants: five places broken, 40 passed and 6 failed; as
  written 45 passed, 1 failed. The five breaks each have their red. The sixth, in both, was
  `FuzzSmoke.EveryTargetIsRegistered`, whose list lacked the new target; mended after, in the
  claims' run.
- The short spread, the levels and the claims' two owed reds: broken, 88 passed and 5 failed;
  as written 102 passed, 1 failed, the one-node level's case that waits for Dagda's G2, red in
  both.

The whole suite was not run.

## 2026-12-26: the first pieces of the cluster design, seen red and green

On buildc, one core, named cases once, on the trial's private prefix.

- `feature/admin-kit` (`d69d5ba`): the test servers stopped at once, and an issuer whose
  certificate has another root. `ServeDrain` 4 of 4 and `NodeIssuers` 6 of 6; all
  five cases that had passed on the old code have been red against a deliberate break.
- `feature/cluster-model`: `4410f2a` the port for object reads and the 500, `53173bf` the
  standing, `b898281` the break-glass, `10daba0` the administrators, `8153cbc` tenants as
  merged fields with decided claims. Only the first is used by the daemon.
- Breaks: two answers of the object reads swapped, 2 of 23 red, the two new cases; the
  claims' two breaks, 6 and 4 of 10 red, all ten between them; the tenant writer's two,
  6 and 6 of 9, all nine between them.
- As written: 229 passed, 1 failed, an intake case (`ACTIVE.md`, "Resume here").

The tree was built whole and committed in pieces; no commit was built by itself. The
whole suite was not run.

## 2026-12-26: a plain PUT never loses to others' writes

On `feature/cluster-model` (`1ec87ec`, `22c7330`), buildc, one core, named cases once.
Red: 170 passed and 4 failed, `NamesNamespace.APlainPutIsMadeHoweverOftenOthersWriteItsPath`
and three `ServeUploads` cases on the words of the 503. On the code: those four pass; 171
passed and 4 failed, all of the one-node level: three older refusal cases that used its value,
since moved to an undefined one, and one that waits for Dagda (`ACTIVE.md`).

## 2026-12-26: handoff, conforming to the cluster design

Where the work stands is `ACTIVE.md`, "Resume here". Done today, on buildc with one
core, named cases only:

- `feature/admin-kit`: the test debt, and `feature/cluster-model`: the first pieces, both in
  the entry above. The way not taken for tenants is in the ignored `build/scratch/way-b/`.

Draft 4g of the design read (changes 52 to 88) and answered, no objection.

The whole suite was not run.

## 2026-12-26: the console trial ended

Three members on three build machines served the Tir Admin console from
2026-12-25 21:32Z to 2026-12-26 15:10Z, on an untagged private prefix, and were
stopped on Tom's word. All three were up, live and ready when they were stopped
and stopped cleanly. The only warnings logged were four expected kinds: the two
relaxations for plain HTTP on loopback, and the store's bridge key
twice. One finding, below us: in a cluster nobody has founded, Dannan logs the
unread roster and the unread served register at INFO, one line each a second,
for ever: 126,000 lines and 32 MB a member in 17.6 hours. The members' files, keys and
claims are gone from the machines; the logs are in the ignored
`build/live/trial-logs/`.

## 2026-12-25: Lugh's tokens at the admin API

On `feature/admin-kit`, for the console trial, on Dannan `c5f15a453`, Dagda
`trial-160` and Lugh's client `d71d9ad`, all untagged.

- `admin.issuers`, `admin.issuer_ca`, `node/issuers` and the root's wiring
  (`ACTIVE.md`, Decisions, "Lugh's tokens at the admin API").
- `NodeSettings`, `NodeIssuers`, `AdminApi`, `Aonbharrd` and `IocCheck`, once
  each: 57 of 63 on the skeleton, the six red being new or changed cases, then 63 of
  63. An issuer's keys are read over a real HTTPS connection with a named root.
- Two builds before it stopped at compile errors in tests, no test run.
- Three members on three machines each read a real Lugh's keys over an ML-DSA-65,
  X25519MLKEM768 front with both relaxations refused: a forged token of the issuer's
  is 401, and 503 at a member given the wrong CA. No real token tried yet.
- Failed key fetches are not logged on this set, as its client has no such
  setting; that comes with Lugh's `902ce5f`.

The whole suite was not run; it runs on the tagged pins.

## 2026-12-25: the IoC check widened, LLMS.yaml, and vite

On `feature/admin-kit`, while Dagda's repin was waited for.

- The IoC audit: the service names nothing outside the root that it should not.
  The check did not look for sockets, event loops, timers, sleeps, file reads,
  `thread_local` or Dannan's concrete adapters, and does now. Red first on all
  18 lines of the new case, then `IocCheck` 5 of 5; the scan takes 41 ms where
  it took 10 s, as its patterns are built once. `std::filesystem::path` and
  `filesystem_error` are values and allowed: the second is what Dannan's
  `durable_create_file` throws.
- `LLMS.yaml` names the file interface, the admin API and the dashboard, and
  passes the format's checker.
- vite 8.4.6, in the lock file; the dashboard's gate 35 of 35. Every other npm
  package is at its latest but react-router, which waits for `tir-admin-ui`,
  and `@types/node`, held at Node 24's.

## 2026-12-25: set-tenant takes every setting, and the tests' schedules cancel

On `feature/admin-kit`, on Dannan `23b3ca39` and Dagda `48b105b7c`.

- `set-tenant` takes `tenant.hosts`, `tenant.entries_max`, `tenant.upload_max`
  and `tenant.index`, and `add-tenant` the index. Red first (four cases).
- The five worker pools of the tests take their schedule from
  `test/fixtures/on_world.h`, whose task can be cancelled, as Dannan 0.16.0
  asks. Red first, against a cancel that did nothing. Not yet built on 0.16.0.
- `ServeSpool*`, `ServeUploads*`, `NamesTenantIntake*`, `NodeSettings` and
  `Aonbharrd` once: 150 of 152. One red was the new index case's own
  expectation, mended: `NodeSettings` 34 of 34 after it.
- The other was `ABodySentInChunksIsAnEntryOfTheLengthThatCame`, which read the
  spool's use without waiting for the worker that closes the file. With that
  close held 3 s it is red at its last line, and green once it waits; green on
  the real code. The first failure's own message was lost, so that this race
  was its cause is likely and not proved. The runner keeps the whole output now.

The whole suite was not run; it runs on the tagged pins.

## 2026-12-25: law 2 reserves a share for background work

`docs/principles-and-laws.md`, `5dae2a7`, text alone; the wording is Dagda's
(`eed9af232`) with our own work named.

## 2026-12-25: the dashboard takes a directory as its path alone

On `feature/admin-kit`. The API lists a directory with a `path` and no
`version`, but the dashboard's `PathItem` required one and its stand-in gave
one. The stand-in's case was red first (22 of 23), then the whole dashboard
gate once on buildd: 35 of 35, with `tsc` and both builds. No screen shows the
version, so nothing on the page changes.

## 2026-12-24: the admin kit's design, as settled and built

Moved from the plan on 2026-12-25; all of it is on `feature/admin-kit`.

- `TheDocumentDescribesWhatIsAnswered` checks our answers, and those of the
  kit's fixed routes, against `admin_document()`, and the kit's served
  document for its paths and scopes only. The rest is on
  Dannan's develop at `9fec587b` (2026-12-24, its gate 3132 of 3132), and
  the second shared pair carries it: `/root/dagda-0160b` on builda, buildb
  and buildc, Dannan `23b3ca39` with Dagda `48b105b7c`, which is read and
  never changed. The new cases were seen red against broken code there, then
  green; the manifest's 404 is the kit's own answer, so its case has no
  break. As written:
  - our five routes carry their summary, parameters, request body and
    responses from `openapi.json`, its `components` references written
    out, as the kit's document has schemas alone; the schemas go in
    `ApiOptions::schemas`, from a function beside `admin_document()` that the
    root calls. The kit adds the path's captures and the `default` answer
    itself. `RouteOptions::list` and `item_schema` are not used: the kit
    would promise a sort by every field, and the paths sort by path alone.
    A page's `limit` is described with the bounds in force. The served
    document is checked whole, and every reference in it must resolve;
  - `RouteOptions::head` in place of each read added for both methods, and
    the case for HEAD takes the kit's own routes too;
  - `Code::internal()` in place of our own in `serve/admin_api.cpp`;
    `short_of_majority()` and its evidence come with Dagda 0.9.0;
  - no `admin.web`: `CommonOptions::manifest` left empty, so the manifest
    answers 404 and not `{}`;
  - `admin.deadline_ms` and `admin.transfer_ms` are settings here, under the
    kit's names and unit and at its defaults, as a slow client is an
    operator's to allow for. `admin.write_deadline` is ours, in seconds,
    and stays; we have no stream, so the stream settings are not declared;
- the settings and the root (`node_admin_test.cpp`, the settings' and the
  listeners' cases), as settled on 2026-12-24:
  - `admin.tokens`, a `Setting::Kind::node` read by `admin::tokens_from`, a
    bad entry refused at start by its name. A `TokenStore` adapter reads the
    settings again through `node::program_reader` on a reload, on a worker
    as the certificates are; a list that cannot be read leaves the old one;
  - `admin.origins`, a list: the origins CORS admits, none by default;
  - `admin.web`, a directory: the dashboard's build (`build/client`), whose
    `tir-admin.json` is the manifest and whose `assets/` the module. None
    given: no module served;
  - the kit's `Common` serves `/health` and `/ready`, as the contract gives
    their bodies, so the operations server is handed no readiness; not ready
    while the node's health is `not_ready` or it drains;
  - `/api/v1/cluster` is drawn from the agreed roster: present is up,
    draining leaving, silent and departed down (the contract's rule). A
    member's version is an advert each member sets, as Dannan carries none;
  - `write_wait` is `admin.write_deadline` and 5 s; `NoCaller` goes;
  - all of it but the wiring is one unit, `aonbharr/node/admin.h`: the
    module's directory read (`read_console_module`), the tokens' adapter,
    the cluster's members from `DannanRoutes::members()` and the roster,
    `/ready` and the checks from `status::Readiness`. `/ready` is open to
    anyone, so it names the checks that fail and never their reasons, which
    may hold a path; `/api/v1/node` gives the reasons, to a reader;
  - the module's site has the directory of the manifest's `entry` as its
    root and is served at that directory's path (`/assets/`), all of it
    immutable, as every name there carries its content's hash. With no
    `admin.web` the manifest answers `{}`, as the kit always serves the
    route: 0.16.0 will answer 404 instead;
  - `http.header_bytes` stays a setting, as nginx's is one, and its default
    becomes Dannan's 64 KiB, which is past nginx's 32 KiB;
  - `/api/v1/cluster`'s id is the cluster id derived from the cluster key,
    which peers already show each other;
  - `admin.web` is read at start alone, and a new console build needs a
    restart: the kit's manifest is fixed when it is made, so listing the
    files again at a reload would serve a module nothing names;
  - a classical certificate pair on a listener is refused at start until
    the browser relaxation is built, as Dannan 0.16.0 adds its settings.

## 2026-12-24: the admin API says why the tenants are not loaded

On `feature/admin-kit`, `8b5e9e4`; the coordinator asked. The 503 before the
first load said only "the server is starting"; to a caller with
`aonbharr:read` it now gives the loader's last failure. The public 503 stays
bare, as the reason may name nodes. Found beside it: the loader forgot its
last failure during each new attempt, so the status key
`aonbharr.tenants.why` went blank; it is kept now. Three cases red, then the
three suites touched (`ServeAdminApi`, `NodeStatus`, `NamesTenantLoader`) once:
50 of 50. The whole suite was not run; it runs on the tagged pins.

## 2026-12-24: keep-both compiles and runs, and the admin kit's suite

- **`feature/keep-both`** (Dannan 0.15.0, Dagda develop `31dd64440`, Ath's
  private prefix): first compile, eight type errors mended. The whole suite
  once: 438 of 440. Both cases that wait on Dagda 0.9.0 are green there. The
  two red were in the tests, which read a space nobody has written to:
  `AChangeOfNoTenantWritesNothing` and
  `TheFirstTenantWaitsForAMemberThatCannotReadTheForm`. The second also hung on
  an order: the node made to say it cannot read the form still could, and
  founded the space when it was asked first, shown by forcing that order. Now
  neither node says it reads the form. The tenant intake's 53 cases once: all
  green. The whole suite has not run since these mends.
- **`feature/admin-kit`** after the merge of the replicated default: the whole
  suite once, 432 of 434, the two red waiting on Dagda 0.9.0.
- Handoff: both branches wait for Dagda's 0.9.0 tag, and the admin kit for
  Dannan's 0.16.0 too. What to look at on the repin is in `ACTIVE.md`, item 3.

## 2026-12-24: `replicated` is the default, and four members to the end

On `feature/register-majority` (Dannan 0.15.0, Dagda develop `cbe0fbf78`).

- **The default level** is `replicated`; `durable` is a tenant's choice, by
  `tenant.durability` too; an upload's answer says how many disks hold it
  (`write.held`). The new cases were red on the old code (5) and green on the
  new. The whole suite once: 414 of 416, the two red waiting on Dagda 0.9.0. The
  dashboard gate once: 31 of 31.
- **Four members**, `try-four.sh`, once to its end, at `cluster.memory_bytes`
  768 MiB: 64 files, eight at once, in 7 s, all 201 and whole on all four; with
  one stopped an upload was 201 in 0.05 s, held 3; with two away uploads were 503
  and a DELETE was 200, which waits on 0.9.0's agreed members; with both back
  every member served every file whole, the one written meanwhile too; all four
  stopped with exit 0. Memory at most: 366 MB on the member that took the upload,
  76 to 185 MB on the others.
- **The same at 512 MiB**, once: the same answers, the 64 files in 10 s, 291 MB at
  most on the member that took the upload, 76 to 159 MB on the others. The
  install plan takes 512 MiB.
- **A member stopped cleanly holds up `durable` for 31 s**, which fits Dannan's
  `dead_after` of 30 s. Sent to Dagda.
- A try before it proved nothing: the script waited for a log line that Dagda
  writes only when its state changes. It now counts the peers each has met.

## 2026-12-24: the unit's first start, D15's bytes, and four real members

On buildc, one core, nice 19, with `feature/register-majority`'s build
(Dannan 0.15.0, Dagda develop `cbe0fbf78`). Each script is in `build/`.

- **The unit**, `try-unit.sh`, once, all as wanted: started and healthy in 2 s,
  as its own user, never enabled, one capability, `NoNewPrivs` and seccomp on;
  custody from a sealed test credential; a tenant taken up on a reload; a file
  put and read back whole, again after a stop and start; killed, and healthy
  again in 10 s. Everything added was removed and seen gone by `getent`,
  `systemctl status` and `ls`; no other service was restarted.
- **D15**, `force-reset.sh` and `force-partial.sh`, once each: the reset is
  captured. HAProxy still handed on the 401, so the 502 was not made again.
  The bytes are described at D15 in the requests file.
- **Four members**, `try-four.sh`, two runs. The first proves nothing: the script
  kept a shell's process id for each daemon's, so its reload reached no daemon;
  mended. The second: four seen by each within a second; a tenant taken up
  by all; 64 files, eight at once, in 6 s, all 201 and whole on all four; one
  member stopped and then a second killed, the site still whole on the rest;
  with two away an upload and a DELETE were 503; with both back uploads were
  taken through three members. **Not as wanted:** with one of four stopped an
  upload was 503, for the `durable` level (`ACTIVE.md`, Decisions). The run
  ended there, before its last comparisons. Memory: 76 MB at most at rest,
  427 MB at most on the member that took the upload, 90 MB on the others.

## 2026-12-24: HAProxy in front of one real member

`build/try-haproxy.sh` on buildc, one core: HAProxy 3.0.11 (Debian's, unpacked
in our own directory with its two OpenTracing libraries) before one daemon of
`feature/admin-kit` on the second shared pair, both on loopback. Two full runs,
the second with a capture added; two earlier ones never started HAProxy, for a
library that was missing, and prove nothing.

As wanted in both, over HTTP/2 and HTTP/1.1: four uploads; the page, the
fallback, the assets, the 404 and the tenant's headers; 16 MB whole; 40 requests
on one connection and 40 with at most 20 at once, every byte compared;
X25519MLKEM768 and X25519 at the front; the admin API not reached through it; a
slow download whole while the member stopped; 503 while it was away and 200 once
it was back.

Not as wanted: a 16 MB upload without its key, sent with `Expect: 100-continue`,
was 502 in the first run and 401 in the second. The member's own answer, read
raw, is a well-formed 401 with `Connection: close`. That fits D15, the close
with the body unread, but the failing run's bytes were not captured.

## 2026-12-24: the admin kit's schemas, HEAD and times, on the second pair

On `feature/admin-kit`: the served document carries our routes' schemas, HEAD
is the kit's, an unexpected failure is the kit's `Code::internal()`, and
`admin.deadline_ms` and `admin.transfer_ms` are settings.

On buildc, release, GCC, the second shared pair (Dannan `23b3ca39`, Dagda
`48b105b7c`), a cold build. Against broken code three of the new cases were
red as wanted; with it put back, green. The whole suite once, `-j1`: 426 of
432. Two are the `NamesNamespace` cases that wait on Dagda 0.9.0.
`TheAdminScopeAloneReads` passes now. The other four were `NodeListeners`
handshake cases, which bound the real port 443, in use on that node: a fault of
the test, which now binds loopback on any free port. After the mend that one
file was rebuilt and `NodeListeners*` run once: 13 of 13. The whole suite has
not run again since the mend. Not run: clang, the sanitizers, fuzz, coverage,
the package.

## 2026-12-24: the daemon's whole start on the admin kit's branch

`feature/register-majority` is merged into `feature/admin-kit` (`806bf0f`),
and with it the case that starts the daemon on the shipped configuration. On
buildb, release, GCC, `-j1`, the first shared pair (Dannan `5ad4c7ea`, Dagda
`c32134309`): red with the hash `9834102` mended put back, for that reason;
then `Aonbharrd.*`, `NamesTenantIntake*`, `NodeListeners*` and the IoC check
once, 75 of 75. Two locals that shadowed another name are renamed. The whole
suite has not run on the merge: it runs next on the second pair.

## 2026-12-24: the plugin's mends from its first trial

On `feature/admin-kit`, asked for by Tir Admin after it drove the plugin
against a real member in Chromium, Firefox and WebKit: a refused save is said
in the form, beside Save, for a change and for a new tenant; a 412 says that
somebody else changed the tenant and offers Reload, and Cancel reads it again
too; an empty Cache-Control shows "none". Three cases, red first. The
dashboard gate is 34 of 34 on builda, with `tsc` and both builds.

## 2026-12-24: the admin API on Dannan's admin kit

On `feature/admin-kit`, off `feature/register-majority`: the admin API, the
console's module, the programs' tokens and the origins go through Dannan
0.16.0's kit; the dashboard lets `aonbharr:admin` read.

The suite once: 425 of 428, on buildb, release, GCC, `-j1`, Dannan develop
`5ad4c7ea`, Dagda develop `c32134309`. The three red: the two that wait on
Dagda 0.9.0, and `ServeAdminApi.TheAdminScopeAloneReads`, a 403 from that
Dannan, mended in its `57a7fb25`. `tools/ci.sh check` clean, 119 sources; the
dashboard's gate 32 of 32 (buildd).

The code was written before its cases were seen red, so each new case was run
once against a deliberate break: 13 of 14 cases in C++ and both in the
dashboard failed for their own break. `NodeAdminTokens` did not: the break took
the setting's name off our message, and the kit's own names it. It was
then red against two better ones: the kit's refusal passed on as it is, and the
tokens kept from the first read. The message was cut to the kit's own, and the
39 cases of the settings and the root pass on it. Not covered by a break: the IoC check's change.

The daemon's first start on its new root failed: the root gave the tokens'
verifier the suite's hash, where the kit takes SHA3-256 alone, and no test
takes the daemon through a whole start. Mended (`9834102`), then one real member on plain loopback
(`build/try-admin.sh`, buildb): the manifest, the module's bytes, 401 and 403,
whoami, the cluster, CORS for the origin given and no other, a tenant added, a
file put and read back, new tokens at SIGHUP, a bad entry leaving those in
force and refused at a start. 78 MB resident at its peak, 23 MB at rest. The
suite was not run again after the mend, which is in the root alone.

Not run: clang, the sanitizers, fuzz, coverage and the package.

## 2026-12-24: the daemon's whole start, in a test

On `feature/register-majority`:
`Aonbharrd.StartsOnTheShippedConfigurationAnswersHealthAndStopsCleanly` makes
the custody as the README's steps for the service do, starts `aonbharrd` on the
generated `packaging/config.yaml` with only what the file leaves to an
operator, asks `/health` until it is 200, and wants exit 0 on SIGTERM. Seen red
with the file's custody credential misnamed. `/health` is 503 from the
listeners' opening until the store is writable, under a second here: as
intended, and what a proxy's check should expect. The `Aonbharrd` cases are 13
of 13 on builda, run once; the whole suite was not rerun, as nothing outside
the tests changed.

## 2026-12-24: the copies kept of each file, and a member on plain loopback

`storage.data.replicas`, on `feature/register-majority`: the members each
file's bytes are kept on, 3 unless set. Three new cases and a row in the flag
table, all red first (the setting unknown; a file on three members of four;
three copies acknowledged where four were wanted), then green:

- with four copies on four members, one cut off serves every file;
- an upload there succeeds with one member away and is 503 with two away.

The upload case first crashed the test program: it walked an array inside a
temporary already destroyed. The case was mended, not the daemon.

The suite once: 411 of 413, the two red that wait on Dagda 0.9.0. builda,
release, GCC, `-j1`, Dagda develop `cbe0fbf78`, Dannan 0.15.0;
`tools/ci.sh check` clean. Not run: clang, the sanitizers, fuzz, coverage, the
package. That a new number is applied to files already stored is read in
Dagda's repair, not run, and members running different numbers are untested
there too.

One real member on plain loopback, driven twice by `build/try-console.sh`: the
fallback and its exceptions, the tenant's security headers, each file's bytes
and caching, 401 without a key, the same after a restart, and a refusal to
start when `tls.relaxations.loopback.plain` is refused. `Cache-Control` is
written from the policy kept, so its directives come back in our order.

Found by it: in one run of the two a refused upload's client saw a connection
reset beside its 401. Dannan's server closes with the body still arriving; read
in its source, reported to it and to the coordinator (D15).

## 2026-12-24: handoff, the majority registers built and first run

Tom ruled, through the coordinator, on writes short of their copies: a 503
stands, and an upload is acknowledged only on a majority of its replication
set (`ACTIVE.md`, Decisions). Written, compiled and not committed, in the working tree of
`feature/register-majority`: the majority registers and eleven new cases, and the
systemd service. P3.3's new text is agreed and waits for the code. Found by
reading: an unconfirmed tenant write answers the wrong code; its tests are
written. Settled with others: the shared codes `timed_out`,
`short_of_majority` and `no_majority`; Dagda's answers on copies and
majorities; and our proposal for each register space's rule, open with Tom.
Dagda develop `cbe0fbf78` on Dannan 0.15.0 is built, library only, and on all
four build machines. Ours was built against it on builda, 410 cases listed;
the thirteen new or changed ran once: 2 green, 11 red, 3 of those as expected
and the other eight explained by reading Dagda's source at that commit:

- a peer that has not opened a space takes none of its heads, and only node 0
  opened it in five cases: the fixture's `serves()` now opens it on every
  node, as each member's namespace does;
- a head a peer took is decoded at a converged read or by maintenance, and
  the simulated stores run without maintenance: the fixture's `holds()` makes
  that read first, as Dagda's own test does, and takes no answer for neither;
- a register's majority is counted over the nodes active now
  (`Exchange::confirm`), and the simulated `dead_after` is 2 s against a put's
  10 s, so a second put on a member cut off needed only itself. The two cases
  about a put's own record keep the peers counted through the cut; the two
  about a lasting cut are left red for Dagda 0.9.0.

None was a fault not already known. The mends, `Uploads::was_written` and the
admin API's two codes were then written and the thirteen run once more: 11
green, and the two left for 0.9.0 red on those assertions alone. Then:

- the suite once, 404 of 410. Beside the two, three cases wrote a space from
  one peer of two before node 0 opened it, which is no majority: they now have
  a third member with it open. The fourth was ours: a put made again wrote its
  own record from what it carried, and now writes what it found, as it is;
- red by deliberate break, the thirteen once each: `majority` false reddens
  the put and the remove during a cut; `settle` answering without a commit
  reddens the put's second try and the put during a cut;
- the suite once more, 408 of 410, the two alone red. builda, release, GCC,
  `-j1`, Dagda develop `cbe0fbf78`, Dannan 0.15.0;
- the DESTDIR install: the daemon, the unit, the system user's file and the
  example configuration, each path filled in. The unit has not been started.

The next steps are `ACTIVE.md`'s.

## 2026-12-23: the Tenants screen searches and sorts the whole list

`3c248eb`, on `feature/listeners`. The screen filtered and sorted only the
page it had loaded; it now asks the service's `q` and `sort`, through
tir-admin-ui 0.1.7's `searching` and `ordering`, and the box waits for a pause
in the typing. The stand-in's `q` missed a tenant's hosts and searched its
durability, and one case asserted that; both now follow the service
(`TheTenantsSearchCoversTheirHosts`). Three new cases. On builda, one core:
4 of 31 red on the old code (the three, and the corrected one), then
`tools/ci.sh dashboard` 31 of 31, `tsc` and both builds clean.

## 2026-12-23: large-object needs sent to Dagda for 0.10.0

Tom ruled (relayed) that Dagda 0.10.0 carries the large-object lifecycle;
Dagda asked for what is current. Sent: sizes, read shapes, restart, how an
object ends, and one change, multipart parts that outlive a connection and
a node (`2026-12-06-requests.md`, G1 and G2). Hosted CI on `develop`
(`bf5f6c5`, `actions/checkout` v7) passed, run 51366179148; reported.
Handoff: nothing in progress; the next steps are `ACTIVE.md`'s.

## 2026-12-23: third-party dependencies to their latest releases

Tom's order, relayed by the coordinator: common packages and dependencies to
their latest versions, our own stack excepted.

- The dashboard, on buildb (one core): `npm audit` found 0 vulnerabilities
  before and after. TypeScript 5.9.3 to 7.1.2, Vite 7.3.8 to 8.4.5 (rolldown),
  Playwright 1.63.0 to 1.66.1, `@types/node` 22 to 24.19.5 (the Pis run Node 24, and CI builds no
  dashboard), `@types/react` 19.3.4,
  react-router 7.18.7 to 7.18.8. react-router 8 waits on `tir-admin-ui`, whose
  0.1.7 asks for `^7.13`. Vitest 5.1.2 is the latest. `tsc` clean, vitest 28 of
  28, the build clean; Vite 8 warns that react-router's `"use client"` may
  not be kept, which matters only to server components.
- The workflows: `actions/checkout` v4 to v7 (`feature/dependencies` off
  `develop`, and on `feature/listeners`); `codeql-action` v4 is the latest,
  and `debian:trixie` is the current stable.
- The dashboard in CI, the coordinator's finding (every part that ships is
  in CI): `tools/ci.sh dashboard` refuses any Node but 24, then `npm ci`,
  `tsc`, Chromium, vitest and the build; `ci.yml`'s `dashboard` job runs it on
  `ubuntu-24.04-arm` with `setup-node` v7. On buildb: 28 of 28 and both builds;
  with the check set to 26 it refused ("built on Node 26, not 24").
- Not ours to move: GoogleTest and the toolchains come from the build
  machines' packages; Dannan and Dagda keep their planned pins.

## 2026-12-22: one member driven with curl

`build/try-node.sh` ran one aonbharrd member on builda (Dannan 0.15.0,
Dagda develop `37e5d90f`) and drove it with curl. Its first runs found two
faults in the composition root, which no suite case reaches:

- `dagda::NodeOptions`'s required `wall`, `files` and `store_files` were never
  set; Dagda refused to make the node ("a node needs a wall clock"). The root
  now hands it the wall clock, the disk and a `PosixLocalStoreFiles`.
- The reload step, added with the stand-down (`78f90be`), captured the start
  step's `stand_downs` path by reference; a SIGHUP read it after it was gone
  and the process aborted with `std::bad_alloc` (red). Captured by value, the
  reload reads both certificates again and the member stops cleanly (green).

Then, on the mended build: ready in 2 s, PUT of 300000 bytes 201, PUT without
the key 401, GET 200 with the same bytes, HEAD with an ETag, 404 for a missing
path, `/health` 404 on the files listener, X25519 alone and TLS 1.2 refused.
A range and `If-None-Match` answer 200 with the whole body: not built, as the
README says. `ci.sh check` 0. `LLMS.yaml`'s RFC 9112 and 9111 lines no
longer say a part does not start.

## 2026-12-22: the stand-down

Tom's ruling of the day ("Skip it, roster checked"): `aonbharrd stand-down
--stand-down-member <id>` leaves the word under `cluster.state`/`stand-down.d`;
the daemon takes it up on a worker at start and on reload through Dannan's
`Nodes::stand_down` and says what came of it. The witness asks only voting
members; `TenantHolding` is format 3 and carries each node's stood-down
members, so a change is refused, naming the members still to tell, until
every live member has; a member that returns is asked again. README ("A
member that has gone") and `LLMS.yaml` carry the command (`78f90be`).

Gates, once each: red on the old behaviour put back behind the new
interfaces, 12 of 14 new cases failing (buildb); the two that hold for the old
code each failed against a deliberate break of the new code
(`NothingLeftIsNothingSaid`, `AMemberBackFromStandingDownIsAskedAgain`, which
now also asks while the member is gone); green, the 14 new cases, then the
suite 399 of 399 (builda); `ci.sh check` 0. On the way: builda was down from
17:38Z to about 17:45Z, and the dev prefix was rebuilt on buildb the same way.

## 2026-12-14: handoff (session paused by Tom)

State: `feature/listeners` pushed to both remotes; the working tree is
clean; no claim held on the build cluster. The dev prefix on builda is
Dagda develop `37e5d90f` on Dannan 0.15.0, and the release build in
`/home/me/aonbharr/aonbharr/build-dev/release` is current with the branch.
Gates today, once each: full suite 385 of 385; dashboard `tsc` clean, vitest
28 of 28, build green; `ServeAdminApi` 24 of 24; `ci.sh check` 0.

Resume with `TODO/ACTIVE.md`, "Next, in order": `stand_down` first, then
`build/try-node.sh`, the README and `LLMS.yaml` corrections, and the
classical certificate settings once Dannan carries `aa420c14`. Read
`tir-admin-ui` 0.1.7's list screens for the Tenants screen's move to `q`.

Waiting: Dannan 0.16.0 (the admin kit: manifest, CORS, whoami, cluster
accepting cursor and limit, the credential check; register forwarding);
Dagda 0.9.0 (majority, G10, the tree key bound), then the pin, the full
gate, LLMS rationalised, the merge into develop, the Macha node, and 0.1.0
only on the coordinator's yes. Tir Admin waits on the packaged listeners and
the served manifest, told both wait on those releases.

Held: the coordinator's 2026-12-11 hold on a Dagda matter stands, lifted
2026-12-14 for version numbers only; ask the coordinator before writing
about it.

## 2026-12-14: the dashboard on tir-admin-ui 0.1.7

The dashboard moved from `tir-admin-ui` 0.1.6 to 0.1.7 and takes the
library's `Overview` (`service="aonbharr"`, with the Dannan panel) and
`dannanRoutes`/`dannanSections` in place of its own Overview. The
production alias of `react-router` was already in `vite.shared.ts`. The
shared Overview pages the cluster with `?limit=50`, which the document and
the stand-in refused; `/cluster` now takes `cursor` and `limit` and its
`next` may be a cursor (Decisions). Gate on builda, once: `tsc` clean,
vitest 28 of 28 (the cluster case's refusal of `limit` became paging, and
the Overview case reads checks as the library draws them), `npm run build`
green, `ServeAdminApi` 24 of 24 on the rebuilt daemon, `ci.sh check` 0.
Playwright's headless Chromium is now installed for root on builda.

## 2026-12-14: the dev prefix on Dagda's cut-off mends

The dev prefix on builda was rebuilt from Dagda develop `37e5d90f` (the
cut-off mends `9d36ab75`, `7f36c8aa`, `6d66aac2`, on Dannan 0.15.0),
installed in `lib/aarch64-linux-gnu`. Aonbharr's exact Dagda pin moved
to the version that tree reports: with the old pin, CMake fell back to
the system's older Dagda and the link failed. A fresh configure with the
prefix in `CMAKE_PREFIX_PATH` finds the prefix's Dagda and Dannan, and the
test binary loads both from it. Gate, once each: the five cut-off cases 5
of 5; the full suite 385 of 385. Told dagda-ee. Answered Tir Admin: the
packaged listeners wait on a Dagda release on Dannan 0.15.0 and the merge
into develop; the manifest, CORS and cache headers are Dannan 0.16.0's
admin kit.

## 2026-12-14: the history carries Tom's address

Tom's ruling: every commit moves to Tom Cully <mail@tomcully.com>. All 238
of his commits on every branch were rewritten, author and committer;
dependabot's two keep their authors. Each branch's tree is the same before
and after. Pushed with leases to both remotes: `develop`,
`feature/one-client-bound`, `feature/single-page-app`, `feature/listeners`
and the dependabot branch, and `github-pull/2` to the forge only. There are
no tags. The commit hashes in these records were moved to the new ones
(57 of them). The old ids are kept in `build/before-author-fix.bundle`, and
the map from old to new is `build/author-rewrite-commit-map.txt`. The repo's
`user.email` is now that address. We pin no sibling by commit hash in-tree;
the dev prefix on builda is built from a Dagda develop commit; the
Dagda ids in these records were moved by Dagda's map (14 of them, 6
distinct), the dev prefix's becoming `d1e9352e`.

## 2026-12-14: the admin API adds and changes a tenant

POST `/api/v1/tenants` and PUT `/api/v1/tenants/{tenant}` (`b65cf62`), as
`2026-12-14-admin-api.md` ("The tenant writes, decided") says. `AdminApi`
takes a `RequestWrite` function that the root binds to
`TenantIntake::request`, with the intake's `request_deadline` from
`admin.write_deadline` (30 s). The body is read whole within
`admin.body_bytes` (1 MiB, 413 past it) and parsed strictly into a
`Tenant`. A PUT needs If-Match (428), compared strongly: a weak tag never
matches and `*` matches any record (RFC 9110 13.1.1). Outcomes: made gives 201 or 200
with the strong ETag, duplicate gives 409, absent 404, changed 412, refused or a bad body 400,
and busy or unavailable 503 with Retry-After. The README documents both settings.
`a2d921a` adds the intake's forced-order case owed since `082b828`: a
request overtaken by another write before its round is answered duplicate
and its file removed.

Gate, builda, dev prefix (Dannan 0.15.0, Dagda develop `d1e9352e`):
the seven route cases red on the unapplied routes (56 others passed), then
`ServeAdminApi.*:NodeSettings.*:NamesTenantIntakeRequest.*` 63 of 63. The
full suite once at `a2d921a`: 385 cases (354 at `953e73a`), 381 passed, 4
failed, all Dagda's known cut-off cases (`ATenantIsNotAddedWhileItsNodeIsCutOff`,
`AnIdRetiredWhileItsMemberWasDownIsNotAddedAgain`,
`AnAddIsNotSaidToBeMadeAfterASplitBeforeItsWrite`,
`NamesTenantWitness.ANodeCutOffNamesThePeersItDidNotHear`).
`AChangeIsMadeToWhatThePeersHold`, red at `953e73a`, passed in this run; it
waits on the same mend and is not counted as fixed. `ci.sh check` 0, 113
sources.

Dagda's pair on candidate `0783e73d` (builda `build-086/pair-0c8.log`, one
run each, the five cut-off cases): maintenance off, 0.8.5 1 of 5 and the
candidate 5 of 5; maintenance on, 0.8.5 4 of 5 (`AChangeIsMadeToWhatThePeersHold`
at its deadline) and the candidate 5 of 5. Sent to dagda-ee, who keeps
`build-086` until their release is settled.

Handoff: push `5c04ee5..` to both remotes after the held-word scan; then
the listeners list in `ACTIVE.md`.

## 2026-12-14: the intake answers a tenant write

`TenantIntake::request()` (`082b828`), for the admin API's POST and PUT.
The members are asked first, the tenants space opened as a round opens it,
so a duplicate, a missing tenant or a record not the one read is refused
with nothing written; otherwise the request's file is left with
`durable_create_file`, so of two writers one wins and the other is busy,
and the round answers it when it removes the file (made) or refuses it
(duplicate, changed, absent, refused: answered and the file removed). Its
deadline (`request_deadline`, 30 s) answers unknown and keeps the file;
stop answers every waiting request unknown. Seen red on a stub, 11 of 11;
then `NamesTenantIntakeRequest` 11 of 11, and the tenant suites 112 of 116,
the four failures the known Dagda cut-off cases.

## 2026-12-14: change format 3, for the admin API's PUT

`TenantChange` format 3 adds hosts (5), durability (6), `entries_max` (7),
`upload_max` (8) and index (9); format 2 is refused. `whole_settings(wanted,
held)` builds the PUT's change: every setting named, headers given whole,
keys untouched. The tests were seen red on stubs first (6 of 12), then
green: `NamesTenantChange` 12 of 12, with the fuzz smoke 14 of 14,
`ci.sh check` 0. The tenant suites ran 101 of 105; the four failures are the
known Dagda cut-off cases (`AChangeIsMadeToWhatThePeersHold` passed this
run). The full suite is still owed before the push. The layout is in the
namespace note and `2026-12-14-admin-api.md`; there is a new fuzz seed.

## The admin API's tenant reads (2026-12-14)

On `feature/listeners`, `e976f6a`, as the note's "The tenant reads,
decided" says. `serve/listing_query` gains `ListShape`:
- `path_list()` keeps one directory in path order, other orders refused
  naming G10;
- `tenant_list()` sorts on id, durability, entries_max, upload_max,
  cache, index and fallback, either way. A state sorts in its values'
  order, a null comes last both ways, and the id breaks the last tie. It
  filters on the same fields, and `q` also searches the hosts.

A sorted list's cursor carries its order and the last item's sort values
and id. A cursor is refused by the other list, under another sort or
filter, or when its sorted id differs from its trailing one.
`AdminApi` answers GET and HEAD `/api/v1/tenants` (sorted and filtered
whole, then paged) and `/api/v1/tenants/{tenant}`. A tenant carries a
strong ETag, the SHA-256 of `names::encode`. Its upload keys show only
their id and scope, never the verifier. Before the first load, the
tenant routes give 503 `busy`. The listing fuzz target now drives both
shapes. No new limit: `admin.page_max` bounds a page of either list.

The nine new cases (five ServeListingQuery, four ServeAdminApi) were red
on stubs, with the other 23 passing. Then once on builda, after the
change: ServeListingQuery 15, ServeAdminApi 17, FuzzSmoke 2 and IocCheck
4, 38 of 38. `ci.sh check` passes. The whole suite is now 363 cases (354
plus 9). The full suite has not run on this commit; it runs at the next
step's gate.

## The admin API's listing, in the root; Dagda's pair (2026-12-14)

On `feature/listeners`. `serve/admin_api.{h,cpp}` (`2deb6ff`, pushed):
`GET`/`HEAD /api/v1/tenants/{tenant}/paths` lists one directory a page,
each subdirectory once, with `cursor`, `limit`, `sort` (path only; the rest
refused, naming G10), `filter` and `q`, and `/api/v1/openapi.json` gives
the document compiled in from `aonbharr/admin/openapi.json`. Every error is
the contract's envelope, no-store. `ServeAdminApi`, 13 cases, restates
ServePathsApi's 11: red against a stub, then 13 of 13 once. `67adae9`: the
root answers it on the operations listener, with `NoCaller` resolving no
credential (401 to every request until the identity provider) and the
operations server's own refusals in the envelope. `admin.page_max`
(default 1000) and `admin.listing_visits` (default 100000) are settings,
with `TheAdminListingsBoundsAreTheOperators`. Once on builda: NodeSettings,
ServeAdminApi and the IoC check, 43 of 43. `ci.sh check` passes.
`953e73a` removes PathsApi and its 11 cases, all restated in ServeAdminApi.
The suite went from 365 cases to 354, the drop being exactly those 11. The
suite once at `953e73a` on builda: 349 passed, 5 failed, all Dagda's (the
four intake cases and the cut-off witness). Since the last full run (346):
the 11 removed; ServeAdminApi's 13, ServeListingQuery's 5 and the settings
case added.

Dagda's pair for dagda-ee, run once each on builda: the four intake cases
plus the cut-off witness case. With maintenance on:
- 0.8.5: 4 of 5;
- `1562bdd0`: 4 of 5.
On both, `AChangeIsMadeToWhatThePeersHold` fails and the rest pass. With
maintenance off, `1562bdd0` gives 2 of 5: the three heal cases need fault
1, mended on develop only. The probe on 0.8.5 with maintenance on: the
heads are converged at generation 4 on both nodes, and the intake made 279
retries. The first failure was a lease release short of its majority;
every later try was an acquire answered "lost: no holder", a fault of
Dagda's lease, sent to dagda-ee. The logs are in
`/home/me/aonbharr/build-086` (`m-run-*.log`, `m-probe3-*.log`).

## The request head and uploads in memory as settings (2026-12-14)

On `feature/listeners`. `http.header_bytes` (default 32768, nginx's four
8 KiB lines, never under `http.header_line_bytes`; it goes with Dannan
0.16.0) sets `dannan::http::ServerOptions::header_bytes` on both servers.
`uploads.writing_max` (default 4, at least 1) sets
`UploadsOptions::writing_max`. Found and mended on the way: the root read
and checked `http.header_line_bytes` but handed it to neither `Files` nor
`Uploads`, which kept 8192 whatever the operator set. Tests:
`TheRequestHeadIsTheOperatorsAndHoldsAWholeLine`,
`TheUploadsWrittenAtOnceAreTheOperators`, and both flags in the names
test. Gate on builda, release build against the dev prefix, the suite
once: 341 passed, 5 failed, all Dagda's (the four intake cases and the
cut-off witness), 346 in all (344 before, plus the two).

## The repin to Dannan 0.15.0 and Dagda develop's node (2026-12-14)

`506d205` on `feature/listeners`, pushed to GitHub and the forge with
`feature/single-page-app`'s last records commit. Dannan 0.15.0 (OpenSSL
only through Dannan; the tests link it for their certificate fixture), the
suite's TLS tuning on each listener, plain HTTP on a loopback listener with
no certificate (`loopback.plain`, refused by
`tls.relaxations.loopback.plain.refuse`), and Dagda develop d1e9352e's node
constructor: the store's key from the cluster key file loaded as version 1
(`node::store_key`, two tests), the root's `WrapSuite`, a WARN naming the
bridge. Every test moved to Dannan 0.15's test API; two tests restated
where the requirement moved (a classical certificate refused when the
listener is set up; the operations listener plain on its default loopback
address). Gate on builda, release build against the dev prefix: the suite
once, 337 passed and 7 failed, then the two restated tests' suites (24)
passed. The 5 left are Dagda's: the four intake cases, and
`NamesTenantWitness.ANodeCutOffNamesThePeersItDidNotHear` new on develop.

Handoff: dagda-ee has both faults, found from our probes on the candidate
`6716212a`. A lagging node learns a peer's newer head and never fetches it,
because only a converged read does. Dagda's tracker counts only the active
roster as holders, so a node cut off long enough answers caught up. Both
are theirs to mend, with a fresh pair on builda when they say. The probe
patches live only in `/home/me/aonbharr/build-086/aonbharr-src` (the
originals as `*.orig` beside it).

## The dashboard tested against a stand-in held to the contract (2026-12-13)

`da93b85`. The stand-in (`dashboard/standin/standin.ts`) is a pure handler,
request in and answer out, with its state, `uptime` and bearer tokens handed
in and no Node types; `dashboard/standin/plugin.ts` adapts Vite's requests to
it for `npm run dev`, where a request without a credential is the page's
session. It answers as `../tir-admin/docs/admin-api.md` says: 401
`unauthorized` with `WWW-Authenticate: Bearer realm="aonbharr"`, 403
`forbidden`, `aonbharr:read` to read and `aonbharr:admin` to change; `/health`,
`/ready` and `/api/v1/openapi.json`; lists sorted, filtered (by value, any of
several, ranges) and searched whole, nulls last, listed values in their order,
the id breaking ties, the cursor carrying the query and refused with another;
If-Match 428 and 412 changing nothing; unknown fields, wrong kinds and bodies
past 64 KiB refused; no-store on every answer.

`aonbharr/admin/openapi.json` (OpenAPI 3.1, Manannan's layout) is the
operations API in the common shape, and the daemon will be held to it.

Gate, on builde (one core), Vitest 5.1.2 with Chromium through Playwright
1.63.0, our vite 7 and TypeScript 5.9 kept (vitest 5 accepts them):

- `tsc` clean; `npm test` once: 28 of 28 (the `contract` project 22 in Node,
  the `screens` project 6 in Chromium); `npm run build` clean.
- Written with the code, so each test was seen to bite by mutation, once
  each: the contract tests went red on five stand-in mutations (the cursor's
  query check removed, the Bearer challenge dropped, nulls sorted first, an
  extra field in whoami, no-store dropped) and the screens tests on three
  (Change offered without `aonbharr:admin`, a file's row opened as a
  directory, a change sent with a fresh ETag instead of the one read).
- `ci.sh check` 0 (108 sources).

## The header line is the operator's, bound where we store or key (2026-12-13)

The coordinator's rule 3, accepted: nginx bounds a request line and each
header line by one buffer of `large_client_header_buffers`, 8 KiB by
default, configurable. Aonbharr's fixed constants for Cache-Control (2 KiB),
the digest fields and the entry's text go. In their place:

- `http.header_line_bytes`, default 8192 (`serve::header_line_default_bytes`),
  refused at start when 0 or past Dagda's tree key bound, naming both;
- applied only where Aonbharr stores or keys what it reads: the request
  target, query counted (414), Cache-Control, the digests and Content-Type
  (400), through `FilesOptions::line_bytes` and `UploadsOptions::line_bytes`,
  each refusing 0; `tenant.cache` is read with it;
- what is stored is bound only by Dagda: `names::path_max_bytes` is
  `dagda::heads::TreeLimits{}.key_max_bytes`, and an entry's text fields only
  by the entry's register value (`entry_text_max_bytes` goes). `encode` now
  refuses an entry past `entry_max_bytes`, as `decode` always did.

Separately, the holding test's duplicated id is built without inserting a
vector into itself, which removes the build's one warning
(`-Wstringop-overflow`).

Gate (builda, release): 10 cases seen red, each for the right reason (400
or 201 where 414 is required; an unbounded 20000-byte text refused; the key
unknown); then the parsers, the entry, the path, the settings, the handlers'
cases, the holding and the fuzz smoke, 80 of 80, with no warning; the full
suite once, 329 ran (4 new), 325 passed, the 4 failures exactly the standing
Dagda intake cases. `ci.sh check` 0 (108 sources); LLMS.yaml passes its
checker.

## The witness names whom a member lags and whom it did not hear (2026-12-13)

A refusal to change a tenant said only "this node is behind its peers". Now
the answer to the tenant question (`TenantHolding`, format 2) carries, for a
member not caught up, the peers it lags (alive and ahead, so repair will
bring it level) and those it did not hear from (which says nothing of its
data), from Dagda's `CaughtUp` through `behind(roster, with)`. The words are
"this node lags its peers: X", "this node is not known to be caught up, as
it did not hear from Y", and for a peer "behind its peers: P, which lags X"
or "..., which did not hear from Y". A current member names none: refused on
encode, and the decoder takes each set strictly ascending, one encoding per
value. A fuzz seed carries a lagging member.

Gate (builda, release): the 7 new cases seen red first (6 in
`names_tenant_holding_test.cpp`, `ANodeCutOffNamesThePeersItDidNotHear` in the
witness's), then the holding, the witness and the fuzz smoke, 22 of 22; the
full suite once, 325 ran, 321 passed, the 4 failures exactly the standing
Dagda intake cases. `ci.sh check` 0 (108 sources).

## The capability fixes of ours, 11 to 13 (2026-12-13)

The coordinator relayed Tom's word, "Fix 11, 12 and 13 now, red first", under
the capability principle (nginx, by RFC 9110 and 9111, the reference). The
design note's "The bounds, by the capability principle" lists each bound
beside nginx's.

- 11, the record bounds (`a211aaf`): a tenant's record, a change and an
  entry are bounded by Dagda's register value bound; the response headers
  only by the record; paths, the index and scopes by 8192 bytes, Dagda's
  tree key bound; an entry's text fields, Cache-Control and the digest
  fields by 8192 bytes. Host and label bounds stay (DNS's own).
- 12, the tenants' set (`4046091`): the count of 1000 became `tenants.bytes`
  (`--tenants-bytes`, `AONBHARR_TENANTS_BYTES`), 256 MiB of keys and records
  by default, never under one record.
- 13, chunked uploads (`8815022`): a chunked body is admitted to the spool at
  `min(upload_max, extent_bytes)` (`Spool::Length::at_most`), and what it did
  not use is given back at the end; past the bound, 413; another coding,
  501; both headers, 400 (Dannan's parser already refused that); neither,
  411 still.

Gate (builda, release): each seen red first (11: 8 cases; 12: 3; 13: 2).
Then `Names*:Serve*:NodeSettings*:Tools*` without the intake, once, 248 of
248; the full suite once, 318 run, 314 pass, the 4 failures being the
standing Dagda intake cases. `ci.sh check` 0 (108 sources); LLMS.yaml passes
its check. Three older cases that pinned the old figures were rewritten to
"just past the bound", none deleted.

## The path put and the upload's second try (2026-12-13)

`Namespace::write` judged the bound on paths on a read and committed with
no condition, so a DELETE between the two let a tenant pass its bound by one
and answered 200 for 201. A put now commits on the version it read (or on
the path holding nothing), and on a conflict reads again, at most 3 times,
then answers unavailable with nothing written. The read uses `get_register`,
since `get` hides a tombstone. An upload whose commit did not finish tries
again on the first try's condition, and is answered as made only if the
record found carries its own upload id, so the entry moves to format 2 with
a 16-byte upload id. The design note says so (`build/scratch/path-docs.py`).
Written in `build/scratch/path/` on 2026-12-11. Before it was copied in, it
was compared with HEAD: the only line it would have undone was the uploads
test's tenant header, at its pre-headers-by-name spelling, put back by hand.

Gate (builda, release): build clean; `NamesNamespace*:NamesEntry*:
ServeUploads*:FuzzSmoke*` once, 63 of 63. Each guard out once, then restored
and rebuilt: `get` for `get_register` turns red
`APutMadeAgainDoesNotUndoADelete` and `AnUploadTriedAgainDoesNotUndoADelete`;
no `expect` turns red `ADeleteBetweenAPutsReadAndItsCommitIsSeen` and
`APutGivesUpWhenOthersWriteItsPathAtEachOfItsTries`; the base not carried
turns red the three `AnUpload...` second-try cases. `ci.sh check` 0.

## Response headers by name (2026-12-13)

Tom's answer: keep the ten security headers and let a tenant add any other
response header by name, less those HTTP answers for. The design is the
namespace note's "Response headers by name". Tenant record format 3 and change
format 2 carry headers as lower-case names with values; `is_tenant_header_name`
holds the token rule and the refusal list; `tenant.headers` takes `Name: value`
from YAML or the repeated `--tenant-headers` flag, with no variable; the
dashboard form has a field for other headers. README and LLMS.yaml say so.

Gate: release build on builda clean; the affected suites once (121 tests):
113 passed, the four cases left to Dagda red as before, four of the new tests
wrong and mended (the record layout still at format 2, three log searches in
upper case); those and `NamesTenant.*` once more, 13 of 13. `ci.sh check` 0,
LLMS.yaml check passes. The tests were written before the code but not run
red alone: against the old code they do not compile.

## 2026-12-13: the add committed, the guards proved

On `feature/single-page-app`: `e874360` (the x86-64 release job), `c9de9f1`
(single-page apps, the tenant change and the add, every member answering),
`2b711ea` (Dagda 0.8.5), with plan records after. `NamesTenantIntake*` once on
builda: 29 of 33; the four failures wait on a Dagda change, and went to
dagda-ee as their reproductions. Each of the six guards taken out once
turns its case red, and the tree was restored. The post-quantum inventory went
to the coordinator and was accepted. Tom: `develop` waits for Dagda's mend.
Handoff: next is the free header names, tests first.

## 2026-12-13 handoff: the add, the 0.8.5 tree, the dashboard built

- Moved to builda at the coordinator's word (no node preferred); the cold
  tree there is on Dagda 0.8.5, so the repin went with it (uncommitted).
- `away2`: the away case 0 of 1, node 2's fresh `caught_up` false with an empty
  `why`. dagda-ee: within the contract, Dagda's to mend (an ask backing off
  past the deadline after a heal). `away3`: passed, 5.3 s.
- The add's code applied; `add-green` 71 of 76: four Dagda's, one ours
  (`add_acme()` left before the lease was given back; mended, not yet run).
- The dashboard built on buildc (typecheck clean, both builds, tir-admin-ui
  0.1.6 at `8f73496`), committed `d09ab02`; Tir Admin mounted it in the console.

## 2026-12-11: the lock the hosted clang job could not see

- `serve/uploads.cpp`: `receive()` and `whole()` take the upload's lock in
  plain sight. Inside the lambda given to `unless_stopped` clang's
  thread-safety analysis could not see it; there was no race.
- The hosted clang job had been red at least since `3ffdff2`, unnoticed, as
  g++ has no such check. The clang step now runs beside the release build
  before a push that changes code, and the hosted result is read once after
  it (CONTRIBUTING.md, "Building and testing").
- Gate: clang build and suite, Dannan 0.14.2 and Dagda 0.8.2, no diagnostics,
  228 of 228 (buildc). The release build was not run again for it.

## 2026-12-11: Dannan 0.14.2

Handoff. What is left of Step 2 still waits on other projects' releases
(ACTIVE.md, "Next, in order").

- The pin is 0.14.2, which gives back the places of broken-off downloads.
  `BrokenOffDownloadsDoNotUseUpTheServer`, which failed on 0.14.1, is on
  `develop` and passes.
- `tools/ci.sh stack` and the README name each library beside its `-dev`
  package, at the same version.
- Gate: fresh release build and suite, Dannan 0.14.2 from a private prefix
  and Dagda 0.8.2 as installed, 228 of 228 (buildb). `aonbharrd` there
  resolves to `libdannan.so.0.14.2`.
- Not run: the changed `stack` step itself, `aonbharrd` serving on a node,
  sanitizers.

## 2026-12-11: what Aonbharr says on the node's Status

Handoff. What is left of Step 2 waits on other projects' releases
(ACTIVE.md, "Next, in order").

- `node/status.{h,cpp}`: the tenants, their paths and the uploads, published
  from the root's three observers at each change. A host two tenants claim is
  named with both. The keys are fixed, and the text under each bounded.
- 6 tests, which failed first against a body that published nothing. Gate:
  release build and suite, Dannan 0.14.1 and Dagda 0.8.2, 227 of 227
  (builda).
- Not run: the root's calls, which no test reaches, on a node; sanitizers.

## 2026-12-11: the drain's hold on a server, and the listeners tried

Handoff. The listeners wait for Dannan 0.15.0 (ACTIVE.md, "Next, in order").

- A drain left behind by a stop no longer holds the operations server, with
  a test that failed first. Gate on `develop`: release build and suite,
  Dannan 0.14.1 and Dagda 0.8.2, 221 of 221 (buildb).
- The listeners and the whole root, on `feature/listeners`: 10 new tests
  failed against first bodies, then 225 of 230 passed with the real ones. The
  5 left need an ML-DSA-65 certificate, which needs Dannan 0.15.0.
- `tools/ci.sh check` passed with nothing read, on a tree git could not list;
  it now fails there. The IoC check's floor is 45 files of the 48 there are.
  Run after the gate: the check step (89 sources) and the 4 `IocCheck` tests.
- Not run: `aonbharrd` serving on a node, sanitizers.

## 2026-12-11: Dannan's in-flight leak, seen from here

- `BrokenOffDownloadsDoNotUseUpTheServer`, on `feature/broken-off-downloads`:
  on Dannan 0.14.1 the first 256 downloads broken off are each a 200, and the
  next is a 503 (buildc, release build). It waits for 0.14.2 or 0.15.0.
- Run: the two `ServeFairness` tests there, one passed and this one failed as
  expected. Not run on that branch: the whole suite.

## 2026-12-11: law 2 in the suite

- `serve_fairness_test.cpp`: with a reader that has stopped reading and a
  large upload half sent, another client's first byte comes within 1 s of
  stepped time. It passed the first time it ran, on the code as it was.
- A second test failed: one address took every exchange the server has. Asked
  of Dannan (D14); the test is kept out of the suite until it can pass.
- Gate: release build and suite, Dannan 0.14.1 and Dagda 0.8.2, 220 of 220
  (builde). Not run: the nodes' half of P3.6, sanitizers.

## 2026-12-11: the README's steps, from its YAML file

Handoff. Next is the root whole, on Dannan 0.15.0 (ACTIVE.md, "In hand").

- The README's file, taken from the README as it stands, at the paths it
  names, with a real `aonbharrd` on one node (builde): custody made, the
  daemon up, a tenant added and taken up on SIGHUP, and exit 0 on SIGTERM.
  Nothing in the README needed changing. It ran in a mount and network
  namespace of its own, so the node kept nothing of it.
- The binary was builde's build of 00:02Z, older than the drain's commits,
  which `aonbharrd` does not use yet. Not tried: more than one node, and the
  packaged daemon under systemd, as neither exists yet.

## 2026-12-11: the drain

Handoff. Next is the root whole (ACTIVE.md, "In hand").

- `serve/drain` (c544c2a): the files server, the uploads and the operations
  server stopped in the note's order. Nothing in `aonbharrd` calls it yet.
- Its test found a fault in the uploads: stopping them did not answer one
  whose client had still to send the rest of its body, which held the files
  server open to the route's idle bound. It is now answered 503 at once.
- The same failure ended the whole test run, by a double free and then a
  hang, both in the test fixtures' order of destruction and neither in
  Aonbharr or Dannan (bb70b0c). The uploads' fixture moved to a header of
  its own (8f6d37c).
- Gate: release build and suite, Dannan 0.14.1 and Dagda 0.8.2, 219 of 219
  (buildc), on the last commit's tree and not on each of the three. The
  download and the upload tests were seen to fail first; the third, a drain
  with nothing in flight, passed the first time it ran, and that was on the
  real drain. Not run: the sanitizers (hosted CI's), the libFuzzer binaries,
  a real client.
- Found by reading, Dannan's: an answer during the write of a 100 overlaps
  it. Dannan confirms it by reading too, and plans its mend for 0.15.0.

## 2026-12-11: the spool in the root, and custody as a setting

Handoff. Next is the root whole (ACTIVE.md, "In hand").

- A test that a commit the store refuses changes no path and gives its place
  back. It passed at first: the code did this already. An unfinished commit
  has no test, as `SimStore` cannot leave one so (noted by Dagda with G9).
- The spool, its opener and the check `aonbharr.uploads` in the root.
- A node without key custody is refused by its settings, exit 2. Found by
  running the daemon by hand: it had failed with exit 1 and Dagda's message.
  The README says how to bring a member up.
- Gate: release build and suite, Dannan 0.14.1 and Dagda 0.8.2, 216 of 216
  (builde). The spool's and custody's tests were each seen to fail first. Not
  run: the sanitizers (hosted CI's), the libFuzzer binaries, more than one
  real node. The README's steps were run with flags, not from its YAML file.
- Found and left: the store starts with its data directory absent, offline
  and degraded. The README says the directory has to exist.

## 2026-12-10: the first tenants, and LLMS.yaml

Handoff. Next is the root whole (ACTIVE.md, "In hand").

- `aonbharrd add-tenant` and the intake that writes what it leaves
  (f2b3f21), both in the root, with the README's section and the manifest's
  entry.
- Gate: release build and suite, Dannan 0.14.1 and Dagda 0.8.2. On stubs the
  20 new tests and the extended settings test failed and 192 passed
  (buildc). With the code, 211 of 213; the two others were wrong about what
  the lower projects promise and were corrected, the code unchanged: a disk
  that fails is a `runtime_error`, and a commit finishes once its own node
  holds it. Then 213 of 213 (builda). Not run: the sanitizers (hosted
  CI's), the libFuzzer binaries, the command on a real node.
- No test has the store fail or refuse a write of the intake's: the
  simulated store was found to have no way to do the first.
- That second finding is Dagda's gap for us (requests, G9): P3.3 waits on it.
- `LLMS.yaml` on GitHub's default branch (494a97a), alone in its commit, as
  Tom asked of every repository (relayed by the coordinator). It passes the
  format's checker.

## 2026-12-10: the operating parts

Handoff. Next is the root whole (ACTIVE.md, "In hand").

- The check `aonbharr.paths` (02709be), in the root; the listing of a
  tenant's paths with its OpenAPI document (c919e97), the spool's opener
  (fdf6c97) and the operations and spool settings (5fe32ab), which nothing
  in `aonbharrd` uses yet. The key's answer moved to a shared file (1cdb859).
- Gate: release build and suite on builde. Against stubs 30 tests failed and
  163 passed. The four of the spool's opener had failed for a fault of their
  fixture (a pool whose reserves held back every thread); with it put right,
  three failed against an opener that starts nothing, and the fourth, that
  it starts once, has been seen failing only for the fixture. Their retries
  first ran on a clock that never woke them, so `StopsTrying` proved
  nothing; on a stepped clock both hold. Then 193 of 193. The suite ran on
  the last commit's tree, not on each of the five. Not run: the sanitizers
  (hosted CI's), the libFuzzer binaries, a real client.

## 2026-12-10: the upload API within one extent

Handoff. Next is the operating parts (ACTIVE.md, "In hand").

- Uploads and deletes over HTTP (2a113a7): upload keys (0047022), a put that
  says whether it replaced (ca58578), the media type's grammar (9b42c99),
  the request reader and the test server shared with GET (4e3d87c), and the
  realm a 401 must name (dff0aeb). Nothing constructs them in `aonbharrd`.
- Gate: release build and suite on builda. Against stubs the 9 key tests,
  then the 21 upload tests and the one for a replaced path failed, with the
  141 others passing. The first run of the code aborted: the upload took a
  `Content-Type` that is no media type, as the entry codec checks only its
  characters, and waited for the body. With the grammar checked, 165 of
  165. The suite ran on the last commit's tree, not on each of the six.
  Not run: the sanitizers (hosted CI's), the libFuzzer binaries, a real
  client.

## 2026-12-10: the spool, and hosted CI passing

Handoff. Next is the upload keys' green run (ACTIVE.md, "In hand: the
upload API").

- `serve::Spool` (77ad5cc) holds an upload's body on disk: the whole length
  taken from the principal's bound and the overall one at admission, and
  given back with the body (the namespace note's "The spool"). Nothing
  calls it yet: the PUT will.
- Gate: release build and suite on builda. Against a stub all 20 new tests
  failed and the 111 others passed. With the code all 20 pass: 131 of 141,
  the 10 failures being the next piece's, nine upload key tests against
  their stub and the 401 that must name a realm. Not run: the sanitizers
  (hosted CI's).
- Hosted CI failed only at the upload to Codecov, which had no token. With
  the upload gone (73ada30) the run passed, all six jobs. It runs for
  `develop` and `main` only (21e8e05), on standard runners.

## 2026-12-10: the digest sent with an upload

Handoff. Next is the spool (ACTIVE.md, "In hand: the upload API").

- `serve::read_digest` reads the SHA-256 of `Content-Digest` (RFC 9530)
  and of the older `Digest` (RFC 3230), bounded, with the `digest` fuzz
  target. Nothing calls it yet: the upload will.
- Dagda answered how an upload is written and committed: no claim, and an
  unfinished commit written and committed again (the namespace note's
  "Upload"). Two asks recorded, G7 and G8. The principles document no
  longer says an upload claims its content.
- Gate: release build and suite on builde. Against a stub 14 of the 15 new
  tests failed, the other expecting no check when no field is sent, and
  the 95 others passed. The first run of the code failed 9 of 111: it
  joined field lines with a separator before the first. With that fixed,
  111 of 111. Not run: the sanitizers (hosted CI's) and the libFuzzer
  binary; the suite smokes the target.

## 2026-12-10: GET and HEAD of a whole entry

Handoff. Next is the upload API (ACTIVE.md, "Next, in order").

- `serve::Files` answers GET and HEAD from a tenant's namespace: Host to
  tenant, path to entry, the object whole in pieces of 256 KiB (the
  namespace note's "Serving an entry"). The root does not construct it yet.
- The namespace test's simulated cluster moved to
  `test/fixtures/paths_cluster.h` (44bba72; 80 of 80 on buildb).
- Two RFC 9112 gaps found by reading Dannan's server core, Host unchecked
  and absolute-form targets refused: asked as D12, agreed by Dannan.
- Gate: release build and suite on builda. Against a stub the 15 new tests
  failed and the 80 others passed; with the implementation, 95 of 95. The
  tests run through Dannan's server over in-memory connections. Not run:
  the sanitizers (hosted CI's), a real client, and P3.2, P3.3 and P3.6.

## 2026-12-10: the namespace per tenant, and the loader's refused open

Handoff. Next is GET and HEAD (ACTIVE.md, "Next, in order").

- A defect in the tenant loader, found by reading and proven by
  `LoadsASpaceThatIsOpenAlready`: an open that passed its deadline but
  landed made every later open refused ("is open already"), so the loader
  retried for ever. A refused open is now settled by trying a watch, which
  Dagda places only on a space open here (`names/adopt.h`).
- `names::Namespace`: a space per tenant opened, counted and followed;
  lookup by the index rule, put under the entries_max guard, remove,
  listing. Wired into `aonbharrd`; nothing serves it over HTTP yet.
- Gate: release build and suite on buildb. With a stub and no loader fix,
  17 new tests failed and the 63 others passed; with both, 80 of 80.
  Not run: the sanitizers (hosted CI's), and `aonbharrd` on the cluster.

## 2026-12-08: Dagda 0.8.2 pinned

- Dagda's pin moves from 0.7.1 to 0.8.2, exactly (0.8.1 was never
  packaged): the register-space collector, which never sweeps a claimed
  object. Nothing broke. Gate: cold release build and suite on buildb,
  63 of 63, `libdagda.so.0.8.2`, no Boost paths under `/usr/include`.
- Tom (2026-12-08): Step 2 resumes until Dannan 0.15.0 lands; then its
  repin comes first.

## 2026-12-07: Dannan and Dagda linked as packages; arm64; the dependency audit

- d775ca3: the Dannan under Dagda need only share the running Dannan's
  minor (Tom's answer). Packaged Dagda 0.7.1 was built on Dannan 0.14.0;
  the exact check failed 6 tests against the nodes' 0.14.1. The new case
  was watched failing on its stub (7 failed), then passing.
- f030ff0: FetchContent removed; `find_package` of the installed
  `libdannan-dev` 0.14.1 and `libdagda-dev` 0.7.1. Gate: cold release build
  and suite on builde, 63 of 63, no Boost paths under `/usr/include`.
- b9640a9: hosted CI on arm64 only (Tom: drop amd64, keep hosted CI);
  minor and patch releases tag on their gate (Tom confirmed the relayed
  ruling; `CLAUDE.md` updated locally, it is not tracked).
- Answered the coordinator: the packages to sign (none staged; 0.2.0's
  `aonbharr` and its dbgsym for arm64 later), the NEED and OWE map, and the
  dependency audit against the siblings' current plans (ACTIVE.md, "From
  the dependency audit"). Dagda confirmed its sanitized packages in 0.9.0.

## 2026-12-07: the dependency audit (link, never copy)

Handoff. Tom's order to all projects, through the coordinator: link
dependencies, never copy in their sources.

- Audit: one finding. The default build fetches Dannan 0.14.1 and Dagda
  0.7.1 by `FetchContent` from the sibling checkouts; sanitizer builds
  compile them with the same flags. OpenSSL, Threads and GoogleTest
  (`libgtest-dev` 1.16 on the nodes) are found; Boost comes only through
  Dannan (`dannan-boost1.92-dev`); no vendored, submodule or lifted
  files. Reported to the coordinator.
- No mechanical swap: the apt repository's newest are `libdannan-dev`
  0.12.1 (no `dannan::testing` exported in the installed 0.9.2) and
  `libdagda-dev` 0.4.0.
- Tom chose: ask Dannan and Dagda for `-dev` debs at the pins, build
  meanwhile against installed prefixes on the nodes, and sanitized
  prefixes for ASan and TSan. In ACTIVE.md; asks sent.
- Dagda relayed Tom's rule that Dagda alone runs the collector. Aonbharr
  already ran none; the upload design now holds a claim on the object
  until the entry's put commits.
- No code changed; no gate run.

## 2026-12-07: Step 2, the tenant loader

Handoff. 9b6a048, 62 of 62 tests (release, the build cluster, `-j2`);
the 9 loader tests watched failing first against a stub.

- `aonbharr/names/tenant_loader.{h,cpp}`: `TenantLoader` as the
  namespace note's "The tenant loader" designs it: open, watch, a
  converged read, a whole load at one head, the catch-up by `changed()`
  published whole, `tenants_max` (law 4), the retry by
  `RetryPolicy::unbounded` on the injected time (discipline 2), a failed
  catch-up loaded again whole (discipline 1).
- `tools/aonbharrd.cpp`: the loader made after the store opens and
  stopped before it; readiness check `aonbharr.tenants`.
- The IoC check forbids `dagda::Node` outside the root (its options,
  `dagda::NodeOptions`, are a value and allowed).
- Found on the way: Dagda opens a register space once on a node. The
  fixture's own open had made the loader's refused, and the refused-open
  test had passed for that reason; the records are now written on a
  peer. Recorded in the note as "One open per node", for the writer.
- `-Wshadow` is fatal on the cluster's GCC and not caught by the Mac's
  check: constructor parameters do not share their members' names.

## 2026-12-07: paused mid Step 2 (the tenant loader)

Handoff. Paused at Tom's word through the coordinator. The loader's
design is committed in the namespace note; its retry is now named as
Dannan's `sched::RetryPolicy::unbounded`, the one work-item policy
(discipline 2), rather than a doubling of its own. Written, neither built
nor committed: `aonbharr/names/tenant_loader.h` (the snapshot, the state,
the options; the implementation is to publish through Dannan's
`contract::Published`) and
`test/names_tenant_loader_test.cpp` (9 tests on Dagda 0.7.1's SimStore,
checked against the pinned headers: a space's form is recorded only once
a head exists, so the refused-open test writes first). Not yet:
registering the test, the stub run, `tenant_loader.cpp`, the root's
wiring, the IoC check's `dagda::Node`. No claims held, no gate counts.

## 2026-12-07: Step 2, the host table, the read plan and the scope rule

Handoff.

- `aonbharr/names/route.{h,cpp}`: `HostTable` (Host to tenant: case
  folded, the port and one trailing dot dropped, exact before a wildcard
  of one label; IP literals, escapes, bad ports and fields past 260
  bytes select nothing; a host two tenants claim is served by neither and
  listed in `conflicts()`); `plan_read` (the index rule's lookups in
  order, the second only on a miss, a 301 for a path not ending in `/`);
  `scope_covers` (segment boundaries). The `host` fuzz target.
- `test/names_route_test.cpp`, 5 tests.
- Lugh's L1 landed on its develop (e6e22d0); its `may()` is the same rule
  as `scope_covers`. Told Lugh a prefix not in Aonbharr's normal form
  matches nothing; Lugh's tools will write normal-form prefixes.
- Gate on builde, 1 core, Release, `-Werror`: 53 of 53, no
  warnings; `check` clean. The first run failed to compile (the test
  lacked `path.h`). Finding: `build/remote.sh` exits 0 when the build
  fails, so a gate is read from the log's `PASSED` line, never the exit
  code. The stub run was again skipped for a full cluster.

## 2026-12-07: Step 2, the tenant record codec

Handoff.

- `aonbharr/names/tenant.{h,cpp}`: `encode`/`decode_tenant` of the
  tenant record, format 1, laid out in the note's table, and the
  grammars `is_tenant_id` and `is_host`. Bounded at 16 KiB, hosts and
  upload keys ascending without repeats, the cache default refusing
  inherit (through the entry's `write_cache`/`read_cache`), the index and
  key scopes checked against `normalise_path`. The entry decoder is now
  `decode_entry`, as `decode` cannot be overloaded on its return type.
- `test/names_tenant_test.cpp` (7 tests: the id and host grammars, the
  byte layout field by field, round trips, 29 refusals, every truncation,
  encode's refusals); the `tenant` fuzz target.
- Gate on builde, 2 cores, Release, `-Werror`: 48 of 48 tests, no
  warnings; `check` clean. As with the entry codec, the stub run was
  skipped while the cluster was full; the tests were written from the
  note before the code.

## 2026-12-07: Step 2, the entry codec

Handoff.

- `aonbharr/names/entry.{h,cpp}`: `encode`/`decode` of the namespace
  entry, format 1, on Dannan's `net::Writer`/`Reader`. Bounded at 4 KiB
  before reading, every undefined value refused, one encoding for each
  entry, and `encode` refuses what `decode` would. The choices the note
  left open (cache flag bits, the max-age marker, text rules, the
  modified range, the gzip id width) are now in the note's table.
- `test/names_entry_test.cpp` (7 tests: the byte layout field by field,
  the gzip tail, each cache bit, round trips, 32 refusals, every
  truncation, encode's refusals); the `entry` fuzz target, which checks
  re-encoding gives the same bytes.
- Gate on buildc, 2 cores, Release, `-Werror`: 41 of 41 tests, no
  warnings; `check` clean. The first run failed to compile on GCC's
  `-Wmissing-field-initializers` (designated initializers leaving out
  `max_age`); fixed with a default member initializer. The stub run (tests
  watched failing) was skipped while the cluster was full and priority
  sessions waited; the tests were written from the note before the code.

## 2026-12-07: Step 2, the path normaliser and the fuzz harness

Handoff, after the pause was lifted.

- `aonbharr/names/path.{h,cpp}`: `normalise_path` gives the namespace key
  (the design note's key rules): percent-normalised, dot-segments
  removed, refusals as `BadPath`; bound 4096 bytes in normal form.
- `aonbharr/fuzz/`: one `<format>_fuzz.cpp` per parser, registered with
  Dannan's harness; `driver.cpp` and a libFuzzer check make each a binary
  with `AONBHARR_BUILD_FUZZING`. The first target is `path`; it checks
  that only `BadPath` escapes and that accepted output is in normal form
  and idempotent.
- `test/names_path_test.cpp` (4 tests, from RFC 3986 6.2.2 and 5.2.4) and
  `test/fuzz_smoke_test.cpp` (2).
- Gate on buildc, 2 cores, Release, `-Werror`: 34 of 34 tests, no
  warnings; `check` clean. The libFuzzer binaries wait for the minor
  release's local matrix.

## 2026-12-07: paused mid Step 2 (the path normaliser)

Handoff. Tom decided the namespace and entry questions (design note
`2026-12-07-namespace-and-entries.md`, "Decided"); Lugh scheduled L1 and
agreed the matching rule. The path normal form was refined to decode every
escape of a character that may stand raw (ACTIVE.md, Decisions). The
normaliser, its table tests and the fuzz infrastructure (`aonbharr/fuzz/`,
the `path` target, `FuzzSmoke`) are written but neither built nor
committed. Paused at Tom's word through the coordinator; no claims held.
No gate counts: nothing was built.

## 2026-12-07: Step 1, the RFC 9110 cases as tables

Handoff. Tom chose tables now, bound later (Dannan has no D1-D3
signatures before 0.16.0's design notes).

- `aonbharr/test/fixtures/rfc9110_cases.h`: the representation (10000
  bytes, `"v1"`, dated), section 13.2.2 transcribed as the oracle, the
  243-case matrix (four precondition fields absent, true or false, on GET,
  HEAD and PUT), 12 field cases (13.1.1-13.1.4: `*`, strong and weak
  comparison, invalid dates, order), 27 range cases (14.1-14.6, 13.1.5
  If-Range, D1's bound of 16, preconditions before Range), each citing its
  clause and listing every answer the RFC allows.
- `rfc9110_tables_test.cpp`: 8 tests checking the tables, the oracle
  against rows read from the RFC, the dates and Content-Range format.
- Gate (builde, 2 cores): `tools/ci.sh release` 28 of 28 tests, no
  warnings; `tools/ci.sh check` clean.
- Next: offered to Dannan as acceptance cases; bound to `serve()` and
  `evaluate()` when D3's design note lands.

## 2026-12-06: published to the forge and GitHub

Handoff. Ilmarinen's session minted the forge token on Tom's word
(`~/.claude/git.tomcully.com/aonbharr`, aonbharr-f6, repo:write). Tom then
asked for both repositories public.

- git.tomcully.com/tomdionysus/aonbharr created public, default branch
  `develop`; remote `forge`, credentials from the token file by a
  repository-local helper (never in a URL or the config).
- github.com/tomdionysus/aonbharr created public, default branch
  `develop`; remote `origin`.
- `develop` pushed to both at e599904. No tags. Hosted CI starts on the
  push; no session watches it.

## 2026-12-06: first commit, Tom's answers, Step 0 through its gate

Handoff. Tom answered by interactive questions (2026-12-06): commit now;
start Step 0; he tells Dannan himself about nghttp2 (D8); set up the
git.tomcully.com mirror, the token through Ilmarinen.

- First commit d579f45 on `develop`, "Set up the repository, specification
  and plan". Nothing pushed.
- Every sibling's answer recorded in `ACTIVE.md`, "Waiting on other
  sessions".
- Ilmarinen asked for the mirror token: it mints only on Tom's word in its
  own session; the request is queued there.
- Step 0 written, through its gate and committed on Tom's word (two
  commits: the skeleton 3343a9d, then CI and documents): the CMake files
  (Dannan 0.14.1 and Dagda 0.7.1 fetched at their tags or found installed),
  the version header, `aonbharr/node/settings` and `versions` (a node
  refuses to start on a linked library that is not its headers' version),
  the composition root `tools/aonbharrd.cpp` (a Dagda store opened under
  the node's state, readiness "aonbharr.serve" not ready), the tests
  (version 2, versions 3, settings 6, the IoC check 4, the daemon as a
  process 5), `tools/ci.sh` (its `boost` step runs Dannan's own at the
  pinned tag), the hosted CI set, `codecov.yml`, `README.md`,
  `CONTRIBUTING.md`, and `build/remote.sh` (gitignored; syncs the tree and
  the siblings' `.git` to a node).
- Gate on builde, 4 cores claimed and released: `tools/ci.sh
  release` 20 of 20 tests in 5 suites, no warnings, 0 paths under
  `/usr/include/boost` in `aonbharrd`, `libdannan` and `libdagda`;
  `tools/ci.sh check` clean over 12 sources (run with the new files marked
  intent-to-add in the node's copy, since `check` reads `git ls-files`).

## 2026-12-06: repository set up, specification and plan drafted

Handoff. The coordinator (Lir Development Cluster session) relayed Tom's
direction of 2026-12-06: "The discussion for the HTTP/S and CDN - write that
into a spec doucument at ~/devroot/aonbharr - contact the aonbharr agent and
direct it to begin spec and plan properly". Its draft was the starting point.

- Repository set up to `CLAUDE-STYLE-2026.md`, stack dialect, GPLv3:
  `CLAUDE.md`, `LICENSE`, `.clang-format`, `.gitignore`, `TODO/ACTIVE.md`,
  `TODO/COMPLETED.md`, `docs/principles-and-laws.md` (the four laws and five
  disciplines restated for a file server, the stack's numbering kept).
  `git init` on `develop`; nothing committed (Tom's word needed).
- basemind initialised: `basemind.toml`, the rules block in
  `CLAUDE.local.md`.
- The draft's claims checked against the sibling trees at named revisions
  (read with `git show`, no working tree touched); corrections are in the
  specification's section 3.
- `TODO/2026-12-06-spec.md` rewritten from the draft as the specification;
  `TODO/ACTIVE.md` holds the phased plan with gates;
  `TODO/2026-12-06-requests.md` the asks of each project.
- Tom decided the four open questions, each as recommended (scope and
  rank, edges in a roster role that does not vote, HTTP/2 through nghttp2
  in Dannan, conditional uploads 501 until Dagda's G3); recorded in
  `ACTIVE.md`, "Decisions", and the specification's section 9.
- Requests sent as plan items to Dannan, Dagda and Manannan; Macha and
  Ilmarinen told of their code moving down; Lugh's asks passed through the
  coordinator, which was told the specification and plan are drafted.
- No code, no build, no test count yet.
