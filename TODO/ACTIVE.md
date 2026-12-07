# Aonbharr - Active Work

Last updated: 2026-12-07. `COMPLETED.md` is the record. The specification
is [`2026-12-06-spec.md`](2026-12-06-spec.md); the asks of the other
projects are [`2026-12-06-requests.md`](2026-12-06-requests.md).

## Resume here

Updated 2026-12-07.

**State.** Step 0 is done and pushed (`develop`, both remotes public).
Tom (2026-12-07): carry on autonomously, commit and push as necessary.
Step 1's tables are through their gate (2026-12-07): 28 of 28 tests,
check clean (`COMPLETED.md`).

**Next, in order.**

1. Bind the tables to `Exchange::serve()` and `evaluate()` when Dannan's
   D3 design note fixes their signatures (waits on Dannan, 0.16.0).
   Dannan (2026-12-07) takes the tables as its D1-D3 acceptance cases,
   agrees ranges in the order asked with coalescing allowed and another
   unit or bad syntax answered 200 whole, and will say when D3's note
   lands.
2. Step 2's pieces that need nothing below: the entry format (versioned
   from 1, with a fuzz target) and the tenant namespace layout, written
   as a design note first.

**Open with Tom.** Lugh's L1 and L2, with him until a Lugh session runs.

## Principles

- The stack's four rules; IoC by plain code with an IoC check; P0
  post-quantum crypto through Dannan's ports, relaxations named, logged and
  refusable, no RSA; leaderless, no single-node case.
- `docs/principles-and-laws.md`: the four laws and five disciplines for a
  file server. Every change touching scheduling, admission, retry or
  recovery cites them.
- Nothing is filled here that belongs below: a gap in Dannan, Dagda, Lugh or
  Manannan is asked of that session and waited for.

## Decisions

- **Home and name** (Tom, 2026-12-06): the file server and CDN edge is
  Aonbharr, its own project. Macha keeps its media serving and moves its
  range and extent code down.
- **Dialect and licence**: the stack dialect, GPLv3, header tagline "The
  File Server and Edge".
- **Scope and rank** (Tom, 2026-12-06): both the origin for our own content
  and a pull-through cache for outside origins, origin first. Ranked after
  P0 and the Ilmarinen mission: Aonbharr plans and sends requests now, and
  the siblings build its asks after those. Reason: P0 is never countermanded
  and the mission is already under way (spec 9.1).
- **Edges join in a roster role that does not vote** (Tom, 2026-12-06),
  asked of Dannan as D9. Reason: edges behind CGNAT come and go, and as
  full members they would move the roster majority (spec 6.4, 9.2).
- **HTTP/2 through nghttp2 inside Dannan** (Tom, 2026-12-06), D8, the
  dependency recorded there. Reason: the framing is intricate and the
  library well tested, and TLS stays in our code (spec 9.3).
- **Conditional uploads answer 501** (Tom, 2026-12-06) until Dagda plans a
  register commit whose condition is decided cluster-wide (G3). Reason:
  today's register condition is per node and last writer wins (spec 5.1,
  9.4).
- **Namespace writes are last writer wins** by Dagda's register stamp
  (spec 5.1).
- **Path scopes in Lugh, gzip only, S3 API after phase 3**: the
  recommendations stand (spec 9.5-9.7); not put to Tom, and come back to
  him only if Lugh declines L1 or phase 3's gate raises S3.
- **Purge is a generation in a Dannan agreement register plus a purge
  bound**: a node serves cached state only while it has confirmed the
  current generation within the bound (spec 5.6).
- **The build fetches Dannan 0.14.1 and Dagda 0.7.1 at their tags** from
  the sibling checkouts (a URL by `-D`), or finds the installed packages
  with `AONBHARR_SYSTEM_DEPENDENCIES`, as Ilmarinen builds. Reason: the
  pins are exact and building never touches `../dannan` or `../dagda`.
- **aonbharrd refuses to start when a linked library's version differs
  from its headers'** (Aonbharr, Dannan, Dagda). Reason: contracts are
  versioned and a mismatch is refused.
- **Phase 3 uploads are capped at one extent** until Dagda's large objects
  (G1) land, rather than cutting content here.
- **Step 1 writes the RFC 9110 cases as tables now and binds them later**
  (Tom, 2026-12-07). Reason: Dannan places D3, D2 and D1 at 0.16.0 and
  after, each with a design note first, so no signature exists to compile
  against. The tables cite their clauses, a test checks them against the
  RFC's own rules, and they are offered to Dannan as acceptance cases.

## Waiting on Tom

- Lugh's L1 and L2, until a Lugh session runs.

## Waiting on other sessions

Each a request for their plan, from `2026-12-06-requests.md`, behind P0
and the Ilmarinen mission:

| Project | Asks | Sent | Answer |
|---|---|---|---|
| Dannan | D1-D11 | 2026-12-06 | Planned after 0.15.0 (crypto ports, IoC, atomic commit), in Dannan's ACTIVE.md "Requested by Aonbharr" (feature/crypto-ports). Order from 0.16.0: D11 (may ride in 0.15.0), D3, D2, D1, D5, D7, D4 (after the Suite feeds listeners), D6, D10, D9 (proof first). D3 reshaped: a read answers `contract::Outcome<Bytes>`, empty piece the end; FileSource over `storage::FileSystem`. D1 is Dannan's own parser; Macha fixes its multi-range 416 itself. **D8 accepted** (2026-12-06): Tom approved nghttp2 in Dannan's session (Dannan's Decisions, bd237b8); last in the order, after 0.15.0, with its own design note first. |
| Dagda | G1, G2, G3, G5, G6 | 2026-12-06 | All planned after P0 and the mission, none declined. G6 first: concurrent misses do not merge today (`hydrate` fetches per caller). G1+G2 go to Tom as a design before building. G5 measured alongside. G3 goes to Tom as a contract change with options (lease-fenced commit, or a round through Dannan's agree); 501 stands meanwhile. |
| Lugh | L1; L2 as a plan item | not delivered: no Lugh session runs; the coordinator passed them to Tom | - (send when a Lugh session runs) |
| Manannan | M1, M3; M2 as a plan item | 2026-12-06 | All planned after 0.6.0 (P0), in Manannan's ACTIVE.md "Aonbharr's requests" (301bd3a, feature/pq-crypto). M3 first: subtree-limited update keys (`POST /api/v1/zones/<zone>/keys`) and TTL 0 challenges already work with certbot dns-rfc2136; still to come are TXT-at-exactly-the-name keys, per-node sealing for many keys, and a version-checked RRset write. M1 next: a design document first (policy field, health checks probed by a quorum, results in Dagda); Aonbharr's readiness becomes one check. M2 after M1. Proving M3 by a real certificate needs a publicly delegated test zone and Tom's go. |
| Macha | range parser and extent cutting moving down, in its own time | 2026-12-06 | No objection; in Macha's backlog. Each move lands at Macha's first minor after D1, D7 or G1 is tagged. Extent cutting may land under Ath's shared data layer rather than directly on G1: Ath and Dagda settle it. |
| Ilmarinen | LFS onto G1, G2, D1, D3 when they land | 2026-12-06 | No objection; in its plan under "After the cluster". Adds to G1: the writer can refuse after the last byte (SHA-256 mismatch) with nothing left behind, and the stream never buffers the whole object (2 GiB). Passed to Dagda. |

## The work, in order

Each step ends at its gate; the gates and proofs are the specification's
section 7. Builds and tests on the cluster under the claim board.

### Step 0: skeleton (needs nothing from anyone)

- `CMakeLists.txt` from the stack skeleton, `project(aonbharr VERSION
  0.1.0)`, the version header, `aonbharr_tests` wired from the first commit,
  Dannan 0.14.1 and Dagda 0.7.1 fetched at their tags or found installed.
- `aonbharr/node/` (settings, linked-library versions) and the composition
  root `tools/aonbharrd.cpp` (`--version`, `--config`); the IoC check test,
  Lugh's `node_ioc_check_test.cpp` the model.
- The hosted CI set after Ilmarinen's, with Dannan's `boost` step run from
  the pinned tag (`tools/ci.sh`, `.github/`, `codecov.yml`),
  `CONTRIBUTING.md`, `README.md` with badges.
- Gate: release build and the suite on the cluster; `tools/ci.sh check`
  clean. **Passed 2026-12-06**: 20 of 20 tests, check clean over 12
  sources.

### Step 1: tests first against Dannan's HTTP interface

- Write Aonbharr's RFC 9110 range and conditional cases as tables
  (`test/fixtures/rfc9110_cases.h`), each citing its clause, with a test
  that checks them against the RFC's own rules. They are handed to Dannan
  as its acceptance cases if it wants them, and bound to `serve()` and
  `evaluate()` once D3's design note fixes the signatures.
- Gate: the tables build and their check passes in the suite on the
  cluster. **Passed 2026-12-07**: 28 of 28 tests, check clean. The
  binding's gate is the tables passing through Dannan's D1-D3.

### Step 2: origin, within one extent (needs D11; D3 to serve ranges)

- Tenants, the namespace in a Dagda register space per tenant, the entry
  format (versioned from 1, a fuzz target), GET and HEAD, the upload API
  (`PUT`, `DELETE`, one extent, spooled, checked, acknowledged at the asked
  durability with evidence), Aonbharr's own upload keys until L1.
- Readiness, drain, access logs, Status; the composition root complete.
- Gate: P3.2, P3.3, P3.6 in the suite; the IoC check.

### Step 3: TLS and names (needs D4, M3)

- Certificates per tenant by SNI, certbot DNS-01 through Manannan, the two
  relaxations (`aonbharr_x25519`, `aonbharr_webpki_ecdsa`) as
  `crypto::Relaxation`s, the RSA-refusing deploy hook.
- Gate: P3.5.

### Step 4: origin complete (needs D1, D2, D5, D7, G1, G2, L1, M1)

- Ranges and conditionals through D3, compression, signed URLs, Lugh
  sign-in with path scopes, large files, multipart upload, the dashboard on
  `@lugh/admin-ui` with OpenAPI, the Debian package, deployment on the
  nodes behind armed reverts.
- Gate: P3.1 and P3.4 on the nodes. Minor release 0.2.0 with the full
  local matrix, once.

### Step 5: edge (needs G6, D9, D10)

- Non-storing members serving from Dagda's cache tier; the purge
  generation and bound; the purge API.
- Gate: P4.1-P4.3. Minor release.

### Step 6: pull-through (needs D6)

- Origins per tenant, RFC 9111 caching, discipline 2 for failing origins,
  the origin TLS relaxation.
- Gate: P5.1, P5.2. Minor release.

### Step 7: HTTP/2, then steering, then HTTP/3 (needs D8, M2)

- Gate: P6.1.
