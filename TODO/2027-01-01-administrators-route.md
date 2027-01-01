# The administrators' admin route

A design, for the coordinator before any code. It carries out the conformance note's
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
| `GET /api/v1/administrators` | `aonbharr:admin` | a page of tokens: `key`, `subject`, `name`, `scopes` |
| `GET /api/v1/administrators/{key}` | `aonbharr:admin` | the token; 410 once withdrawn; 404 if never seen |
| `PUT /api/v1/administrators/{key}` | `aonbharr:admin` | makes (201) or changes (200) it; 410 if withdrawn |
| `DELETE /api/v1/administrators/{key}` | `aonbharr:admin` | withdraws it for good: 200, and 200 again if already withdrawn |
| `GET /api/v1/issuers` | `aonbharr:admin` | a page of issuers: `id`, `url`, `root` (PEM) |
| `GET /api/v1/issuers/{id}` | `aonbharr:admin` | the issuer; 410 once withdrawn |
| `POST /api/v1/issuers` | `aonbharr:admin` | a new issuer, its 16-byte id drawn here: 201 with `Location` |
| `PUT /api/v1/issuers/{id}` | `aonbharr:admin` | changes it: 200; 404 if never made; 410 if withdrawn |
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
  list of who may change the cluster is the admin's business (question 1).
- The tokens and issuers of a node's own settings (the break-glass) are not records and are
  not listed here; a node's status says it holds some and names none.

## What a write says

- It is judged on what this node holds and never refused because other nodes are out of
  reach (the six rules, 2 and 5). It answers the short spread as every write does:
  `Tir-Spread: held=<n>, sought=<m>` and `"spread": {"held", "sought"}`, 200 or 201,
  never 204.
- A withdrawal is the key `withdrawn/<key>`, written once and never removed; a record with
  one answers 410 on this node from then on, and a PUT of it is 410 and writes nothing. A
  change made cut off elsewhere does not bring it back: the reading ranks the withdrawal
  first (`administrators_of`).
- `If-Match` is refused (412 with the reason), as no node can promise that nobody else
  changed a merged object. `If-Held` is taken once Dannan 0.16.0 brings `Call::if_held`;
  until then the field is ignored, as for tenants.
- The last administrator. A withdrawal that would leave this node's view with no token
  holding `aonbharr:admin` is refused, 409, naming the reason. It is judged on this node's
  view only, so two nodes cut off from each other could each withdraw one of the last two;
  the way back is the break-glass, a new token put in a node's settings (Tom's ruling on
  break-glass). Question 2 asks whether to keep this guard at all.
- Each write is logged at INFO with the key or id, the scopes and the caller's subject,
  never a token.

## The page

A screen of the dashboard, "Administrators", on the library's components, by the admin
base (`../tir-admin/docs/admin-base.md`): real paths (`/administrators`,
`/administrators/{key}`, `/issuers`, `/issuers/{id}`) under the injected base, refresh and
hard links working, dark and light.

Making a token has one question (question 3). Recommended: the page draws 32 random bytes
with `crypto.getRandomValues`, shows the token once to copy, and sends only its SHA3-256.
The browser's WebCrypto has no SHA3, so the page carries SHA3-256 written by hand
(Keccak-f[1600], about 150 lines, checked against the FIPS 202 vectors), not a library.
The other way is a command, `aonbharrd token`, that prints a token and its hash on the
operator's own machine, with the page taking only a hash.

## Tests, red first

- The routes and their scopes; 401 and 403; each bound at its edge and one past it.
- A PUT makes, a second changes, the spread says how many hold it.
- A withdrawal wins over a change made later on another node, and over one made before
  and brought after; a withdrawn key is 410 on GET and PUT and is never listed.
- A withdrawal sent twice is 200 twice and writes one marker.
- The last `aonbharr:admin` token in the node's view is not withdrawn (if question 2 keeps
  the guard).
- `If-Match` is refused; the page's SHA3-256 against the FIPS 202 vectors; the document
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

## Questions

1. Reading the list takes `aonbharr:admin` (recommended) or `aonbharr:read`?
2. Refuse withdrawing the last `aonbharr:admin` token in the node's view (recommended), or
   allow it, leaving the break-glass as the way back?
3. Tokens made in the page, with SHA3-256 by hand (recommended), or by a command, with the
   page taking only a hash?
