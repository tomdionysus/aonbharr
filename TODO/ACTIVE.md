# Aonbharr - Active Work

Last updated: 2026-12-07. `COMPLETED.md` is the record. The specification
is [`2026-12-06-spec.md`](2026-12-06-spec.md); the asks of the other
projects are [`2026-12-06-requests.md`](2026-12-06-requests.md).

## Resume here

**State.** Steps 0 and 1 are done. Step 2 has the path normaliser, the
fuzz harness, the entry and tenant record codecs, and the host table,
read plan and scope rule (`aonbharr/names/`, `aonbharr/fuzz/`), 53 of 53
tests; all on `develop`, pushed to `forge` and `origin`. Step 2's pure
pieces are done. Tom (2026-12-07): carry on autonomously, commit and
push as necessary. Dagda, Ilmarinen and Manannan have priority on the
build cluster. `build/remote.sh` exits 0 on a failed build: read the
log's `PASSED` line.

**Paused** (Tom, through the coordinator, 2026-12-07: "Pause everything
except tir ml"). Start nothing until Tom says resume. No claims held.
The loader's header and tests are uncommitted in the working tree, not
built; the pinned headers read for them are extracted under `build/ref/`.

**Next, in order.**

1. The tenant loader, in progress. Its design is the namespace note's
   "The tenant loader" (committed). Written, not built or committed:
   `aonbharr/names/tenant_loader.h` and
   `test/names_tenant_loader_test.cpp` (9 tests on `SimStore`). Next:
   register the test, watch it fail, write `tenant_loader.cpp`, wire it
   in the root with the readiness check `aonbharr.tenants`, add
   `dagda::Node` to the IoC check's forbidden names, gate on the cluster.
2. Bind the RFC 9110 tables to `Exchange::serve()` and `evaluate()` when
   Dannan's D3 design note fixes their signatures (Dannan says when).

**Open with Tom.** Nothing. Tom (2026-12-07): Aonbharr carries on as
planned; the coordinator's "step 0 waits until after the mission" is not
about Aonbharr.

## Open items

| Owner | Items | Waits on |
|---|---|---|
| Dannan | D11, D3, D2, D1, D5, D7, D4, D6, D10, D9, then D8 (nghttp2, approved), in that order | 0.15.0 (crypto ports); D11's constants may ride in it. D3: a read answers `contract::Outcome<Bytes>`, empty piece the end; FileSource over `storage::FileSystem`. D4 after the Suite feeds listeners; D9 proof first. Takes the RFC 9110 tables as D1-D3 acceptance cases. |
| Dagda | G6 first, then G1+G2 (design to Tom), G5, G3 (contract change to Tom) | P0 and the Ilmarinen mission. |
| Manannan | M3, then M1 (design first), then M2 | 0.6.0 (P0). Proving M3 by a real certificate needs a delegated test zone and Tom's go. |
| Lugh | L1 (path scopes beside `TopicGrants` in `client/scopes.h`), L2 (DPoP verifier in `lugh_client`, injected jti store and clock) | L1 landed on Lugh's develop (e6e22d0), in its next release; `may()` is the same rule as `scope_covers`, and Lugh's tools write normal-form prefixes. L2 after Lugh's P0. Lugh reports each landing. |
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
- **The build fetches Dannan 0.14.1 and Dagda 0.7.1 at their tags**, or
  finds installed packages with `AONBHARR_SYSTEM_DEPENDENCIES`: pins are
  exact and building never touches the sibling trees.
- **aonbharrd refuses to start on a library version mismatch** with its
  headers: contracts are versioned and a mismatch is refused.
- **Phase 3 uploads are capped at one extent** until G1, rather than
  cutting content here.
- **Namespace and entries** (Tom, 2026-12-07, the design note's
  "Decided"): index documents as Apache, nginx and Caddy do (per-tenant
  name, default `index.html`, 301 to add the slash, no listings);
  Last-Modified is the upload's acceptance time; the entry bound is a
  per-node guard; tenant ids are Aonbharr's own text in Lugh's path scopes.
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
