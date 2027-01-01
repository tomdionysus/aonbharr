# The administrators' admin route

A design, for the coordinator before any code, amended by its answers (below). It carries out the conformance note's
"Administrators" (`2026-12-26-cluster-conformance.md`): tokens and issuers are records of
the merged space `aonbharr.administrators`, where the later write wins and a withdrawal is
final (Tom: "removing an administrator is FINAL. A removal marker beats any later edit, and
is kept for good. Adding the person again makes a new id."). The records and their encoding
are written (`node/administrators.h`); this is the route that makes and withdraws them, and
the page for it.

## Routes

On Dannan's admin kit, beside the tenants (`serve/tenant_api.h`), by the stack's contract
(`../tir-admin/docs/admin-api.md`, "Changes"):

| Route | Scope | Answer |
|---|---|---|
| `GET /api/v1/administrators` | `aonbharr:admin` | a page of tokens: `key`, `subject`, `name`, `scopes`; one that cannot be read is `key` and `unreadable` |
| `GET /api/v1/administrators/{key}` | `aonbharr:admin` | the token, or `key` and `unreadable`; 404 `aonbharr.withdrawn` once withdrawn; 404 `not_found` if never seen |
| `PUT /api/v1/administrators/{key}` | `aonbharr:admin` | makes (201) or changes (200) it; 409 `aonbharr.withdrawn` if withdrawn |
| `DELETE /api/v1/administrators/{key}` | `aonbharr:admin` | withdraws it for good: 200, and 200 again if already withdrawn |
| `GET /api/v1/issuers` | `aonbharr:admin` | a page of issuers: `id`, `url`, `root` (PEM) |
| `GET /api/v1/issuers/{id}` | `aonbharr:admin` | the issuer; 404 `aonbharr.withdrawn` once withdrawn |
| `POST /api/v1/issuers` | `aonbharr:admin` | a new issuer, its 16-byte id drawn here: 201 with `Location`; 409 naming the id if this node holds its URL |
| `PUT /api/v1/issuers/{id}` | `aonbharr:admin` | changes it: 200; 404 `not_found` if never made; 409 `aonbharr.withdrawn` if withdrawn |
| `DELETE /api/v1/issuers/{id}` | `aonbharr:admin` | withdraws it for good, as for a token |

- `{key}` is the token's SHA3-256 in lower-case hexadecimal (64 characters). The route
  takes the hash, never the token: a token is never sent to a page or a route. A PUT with
  a key it does not make is an identity the client chose, which is safe because the key is
  the hash of 32 random bytes the client drew; a key of the wrong form is 400.
- A token's body is `{"subject", "name", "scopes"}`. `scopes` are the scopes Aonbharr
  knows (`aonbharr:read`, `aonbharr:admin`); another is 400, as a setting that did nothing
  would be taken for one that did. Text bounds are those of the record (256 bytes, 64
  scopes, 64 KiB for an issuer's root), past them 400; a body past 1 MiB is 413.
- Reading them takes `aonbharr:admin`, not `aonbharr:read`. A hash gives no way in, but the
  list of who may change the cluster is the admin's business.
- A record that cannot be read (`administrators_of`'s `refused`) grants nothing. It is
  listed by its key with `"unreadable": true`, as a tenant is, so it is never hidden, and a
  DELETE withdraws it like any other.
- The tokens and issuers of a node's own settings (the break-glass) are not records and are
  not listed here; a node's status says it holds some and names none.

## What a write says

- It is judged on what this node holds and never refused because other nodes are out of
  reach (the six rules, 2 and 5). It answers the short spread as every write does:
  `Tir-Spread: held=<n>, sought=<m>` and `"spread": {"held", "sought"}`, 200 or 201,
  never 204.
- A withdrawal is the key `withdrawn/<key>`, written once and never removed; a record with
  one answers 404 `aonbharr.withdrawn` to a GET on this node from then on, saying it is final
  and the key or id is never used again, and a PUT of it is 409 `aonbharr.withdrawn` and writes
  nothing: a PUT can make a record, so a 404 would deny a name the caller may make, and the
  refusal comes from the record's own state. The contract's error table (Tir Admin's
  `docs/admin-api.md`) has no 410 or 501, and a service's own code takes one of its statuses,
  which Dannan's kit enforces; so the code carries the difference. A
  change made cut off elsewhere does not bring it back: the reading ranks the withdrawal
  first (`administrators_of`).
- `If-Match` is refused (412 with the reason), as no node can promise that nobody else
  changed a merged object. `If-Held` is taken once Dannan 0.16.0 brings `Call::if_held`.
  Until then a request that carries it is refused, 400 `aonbharr.if_held` saying this version
  does not take it yet and nothing was written (the table has no 501), and never run
  unguarded: a guard dropped in silence is a write its caller believed was guarded. The
  tenants' API does the same, in the same change.
- No guard on the last administrator. A withdrawal always goes through. A guard that
  counts tokens would miss an administrator who comes through an issuer, would let a real
  lock-out pass (the last issuer withdrawn, or a PUT that drops the scope), and would
  refuse to withdraw a stolen token because it is the last one. Instead the answer to a
  DELETE, and to a PUT that takes `aonbharr:admin` away, says what this node's view still
  holds: `"remaining": {"admin_tokens": <bool>, "issuers": <bool>}`. The page asks for
  confirmation beforehand, in plain words, when neither would be left, and names the
  break-glass (a token in a node's own settings) as the way back.
- A copy that is not whole. While this node's copy of the space is not whole (no entry
  yet, or still catching up: what `HeldAdministrators`' `lacking` reports), a GET and a
  list answer 503 with that reason, as the verifier does, never a short list that looks
  complete, nor a 404 or a withdrawal stated as fact. A DELETE still goes through: the marker is
  written and the answer says `"whole": false`. A PUT goes through too and answers 200,
  never 201, with `"whole": false`, since whether the record is new cannot be told; a
  withdrawal this node has not heard of yet wins over it when it arrives.
- Two issuers with one URL. A POST whose URL this node already holds, in a record not
  withdrawn, is 409 naming that record's id, and writes nothing. Two nodes apart can
  still each make one. Both then stand, as two administrators each chose to trust that
  root, and a call to the issuer is checked against either root; the list marks each with
  `"same_url": [<the other ids>]`, so that one can be withdrawn.
- Withdrawing an issuer. Every request is verified anew against this node's copy as it is
  then, and nothing is kept per sign-in. So from the moment the withdrawal is in this
  node's copy, the next request carrying a token from that issuer is refused (401),
  however long the token has left to run, and the keys read from that issuer are dropped.
- Each write is logged at INFO with the key or id, the scopes and the caller's subject,
  never a token.

## The page

A screen of the dashboard, "Administrators", on the library's components, by the admin
base (`../tir-admin/docs/admin-base.md`): real paths (`/administrators`,
`/administrators/{key}`, `/issuers`, `/issuers/{id}`) under the injected base, refresh and
hard links working, dark and light.

Tokens are for programs; people sign in through an issuer, never by pasting a token. The
page makes no token and computes no hash. It names the command that does,
`dannan-admin token` (Dannan's tools, from 0.16.0), which draws a token, prints it once
and prints the line with its hash, and it takes the subject, the name, the scopes and
that hash. There is no `aonbharrd token`, and no SHA3-256 in the page.

## Tests, red first

- The routes and their scopes; 401 and 403; each bound at its edge and one past it.
- A PUT makes, a second changes, the spread says how many hold it.
- A withdrawal wins over a change made later on another node, and over one made before
  and brought after; a withdrawn key is 404 `aonbharr.withdrawn` on GET, 409 on PUT, and is never listed.
- A withdrawal sent twice is 200 twice and writes one marker.
- The last `aonbharr:admin` token and the last issuer are withdrawn like any other, and
  the answer's `remaining` says so; a PUT that drops the scope says so too.
- An unreadable record is listed by key as `unreadable`, and a DELETE withdraws it.
- A request with `If-Held` is 400 `aonbharr.if_held` with the reason and writes nothing, here and on the
  tenants' API.
- While the copy is not whole: GET and the list are 503 with the reason; a DELETE writes
  its marker and says `"whole": false`; a PUT is 200 with `"whole": false`, never 201.
- A POST of a URL this node holds is 409 naming the id; two issuers with one URL made
  apart both stand, marked `same_url`, and a call is checked against either root.
- A token from an issuer is refused on the first request after the withdrawal is in this
  node's copy.
- `If-Match` is refused; the document
  (`admin/openapi.json`) describes every answer.

## Limits beside the reference's

nginx has no administrators of its own; its nearest is a file of users reread on reload,
with no bound but the file. Ours: a page of 100 unless asked, at most 1000
(`ListingBounds`), as for every list; the record's own text bounds above. None is met by
legitimate use.

## What it waits for

Dagda's G1 (a space opened with its kind and rule) and Dannan's `member` event (step 7)
for the seed; the route itself is written against our port with its fake now, and runs on
the real space with the adapters.

## The coordinator's answers (2027-01-01)

1. Reading takes `aonbharr:admin`.
2. No guard on the last token: the answer's `remaining` field and the page's
   confirmation instead.
3. The page takes a hash, made by `dannan-admin token`.

The mends above follow from them: unreadable records shown, `If-Held` refused until
0.16.0, the copy that is not whole, two issuers with one URL, and withdrawing an issuer.
