# The namespace and the entry format (Step 2)

Design note, 2026-12-07, before any of Step 2 is written. It fixes how
Aonbharr keeps tenants and paths in Dagda's register spaces (spec 5.1, 5.2,
5.9) against Dagda 0.7.1, re-read against 0.8.2 for the namespace
component, and the two stored formats, versioned from 1. Decisions for Tom are at the end, each with a recommendation.

## What Dagda gives (0.7.1, `docs/guide/registers.md`)

- A register space: string keys (at most 8192 bytes, the tree's
  `key_max_bytes`) to a value of at most 64 KiB and at most 4096 refs
  (object ids the register claims; the collector keeps them while named).
- Last writer wins by `(HLC stamp, node id)`; a remove is a tombstone,
  kept for a 30-day window by default. A conditional op is checked against
  this node's view only (hence 501 for conditional uploads, Decisions).
- Reads at the current view or at a named head; `list` by prefix in key
  order, paged and bounded by operations and deadline; `heads().watch`
  plus `changed()` to follow a space from a loaded head at the cost of the
  change.
- `ObjectId` is SHA-256 of the plaintext at 0.7.1; Dagda's layout v20
  (in progress) moves to SHA-384. Aonbharr stores the id with its length
  and never assumes it is a content digest it can show a client.

## Spaces

- `aonbharr.tenants`: one register per tenant, key the tenant id, value
  the tenant record. Every node holds it; it is loaded at one head at
  start and followed by watch and `changed()`.
- `aonbharr.paths.<tenant id>`: one per tenant, key the path, value the
  entry. Opened at start for every tenant in the record set, and when a
  tenant appears; served no more when one is removed, though it stays open
  on the node, as Dagda closes no space. All spaces use Dagda's
  `defaults()` (HLC, 30-day tombstone window, every node): an upload to a
  path removed within 30 days is an ordinary newer write.
- Every space of ours is opened with `majority` set beside the defaults
  (2026-12-23), so that a write a client was told of outlives the node that
  took it: a commit finishes only once the majority Dagda counts holds it.
  It counts the nodes active now, so a member cut off until it counts no
  other as active commits alone, until Dagda 0.9.0 counts the agreed
  members. The head does not record the option:
  it binds the node that opened with it, so all the opens take the one
  function, `names::register_options()`.
- **No removal that matters for access is a remove** (2026-12-11). A newer
  write says what is so now; a remove only leaves nothing.
  - An upload key is revoked by writing the tenant's record without it.
  - A tenant is retired by a record with no hosts and no keys, which format 1
    allows, and never by a remove. Nothing retires one yet.
  - A deleted file is a remove.
  - A node is not started on old state, a restored backup or a disk long
    unused, except as the operator's document says. That document is not
    written yet, and is needed before the first deployment.
- A tenant id is `[a-z0-9-]{1,63}`, not starting or ending with `-`:
  it appears in a space name and in logs, so it is never free text.

## The key: a path

The key is the request target's path in one normal form, so that one
resource is one key and two keys are never one resource (RFC 3986 6.2.2,
RFC 9110 4.2.3):

- It starts with `/`. Dot-segments are removed (RFC 3986 5.2.4), an
  escaped dot counting as a dot; a final dot-segment leaves the slash.
- Percent-encoding is normalised: the escape of any character that may
  stand in a segment as itself (unreserved, sub-delims, `:`, `@`) is
  decoded, so `/a%3Ab` and `/a:b` are one key; every other escape (`/`,
  `%`, space, other characters a path may not carry, non-ASCII bytes) is
  kept with upper-case hex. `%2F` stays encoded, so it never splits a
  segment.
- Refused (400): a NUL or control byte, decoded or not; an escape that is
  not two hex digits; a raw character a path may not carry, or a raw
  non-ASCII byte; an empty segment (`//`); a `..` above the root; an input
  over three times the bound, or a path over 8192 bytes in normal form
  (Dagda's tree key, "The bounds, by the capability principle"). The query is not part of the key.
- Case is kept: `/A` and `/a` are two paths, as on any HTTP server.
- `/docs/` and `/docs` are two keys. How a path ending in `/` is served is
  the index rule under "Reads, writes and bounds".

The normaliser is a parser of untrusted input: bounded, a table test
from RFC 3986's examples, and a fuzz target.

## The entry, format 2

Encoded with Dannan's `net::Writer` and read with `net::Reader` (bounded
strings, `finish()` refusing trailing bytes), as Dagda's own registers
are. The value is at most about 1 KiB; the decoder refuses anything over
4 KiB before reading it.

| Field | Encoding | Meaning |
|---|---|---|
| format | u8 = 2 | Any other value is refused. |
| kind | u8 | 1: one object. 2: a large object (G1), refused until G1 lands. |
| content | bytes, 32 or 48 | The Dagda object id (or G1's root); also the register's only ref, or first of two. |
| length | u64 | The representation's length in bytes. |
| sha256 | raw 32 | SHA-256 of the content, checked at upload; `Content-Digest` and LFS use it. |
| media type | string, 1 to 255 | RFC 9110 8.3.1 `type/subtype` with parameters, its grammar checked at upload; the codec allows only visible ASCII, space and tab, so a stored value can never end a header. |
| modified | i64 | Last-Modified, whole seconds since the epoch (HTTP-date resolution), 0 to 253402300799 (9999-12-31T23:59:59Z, the last an HTTP-date carries). |
| access | u8 | 0: public. 1: private (a token, or a signed URL once D7 lands). |
| cache | u8 flags, u32 | Flags: 0x01 inherit the tenant's (alone, nothing else set), 0x02 `no-store`, 0x04 `no-cache`, 0x08 `immutable`, 0x10 `max-age` given; any other bit refused. Then `max-age` seconds, 0 when not given. |
| gzip | u8 0 or 1; then bytes, u64, raw 32 | A stored gzip representation (spec 5.2, 5.3): object id (the content id's width), length, SHA-256; its id the second ref. Absent in Step 2. |
| principal | string, 1 to 255 | Who uploaded it, for the access log and Status; visible ASCII only. |
| upload | raw 16 | The upload that wrote it, drawn at random for each; never all zero. What tells an upload's own record from another's of equal content. |

Format 1 had no upload id and is refused: no entry exists outside the
tests.

Each entry has exactly one encoding: `encode()` refuses what `decode()`
would, and the fuzz target checks that whatever decodes re-encodes to the
same bytes.

- The entry's **version** is the register's `(stamp, node)` as Dagda
  answers it; it is not repeated in the value. Upload evidence carries it.
- The **ETag** is derived, never stored: `"<content id hex>"`, and
  `"<gzip id hex>.gz"` for the gzip representation (spec 5.2). Two paths
  with one content share a tag, which RFC 9110 8.8.3 allows.
- The refs are exactly the content id and, when present, the gzip id; the
  decoder checks that the register's refs match the fields, and refuses
  the entry otherwise.
- The codec is plain code in `aonbharr/names/` (one namespace per
  directory): `encode(const Entry&)` and `decode(span)` with a table test
  of the byte layout, round trips, every refusal, and a fuzz target.

**Writes.** A put is committed on condition that its path is still at the
version the namespace read, or still holds nothing. Where another's write
came first, the path is read again and the put tried again, at most 3 times,
and then refused as unavailable (503) with nothing written. So what a put
answers, a new path or one replaced, and the tenant's count of paths are
those of the commit that was made, not of a read before it. A DELETE carries
no condition: it says that the path shall hold nothing, whatever it held.

The condition is judged on the node's own view, so the bound on a tenant's
paths is exact for the puts of one node and approximate across nodes: puts
made on several nodes at once may pass it by as many as were under way.

## The tenant record, format 1

Same codec, at most 16 KiB.

| Field | Encoding | Meaning |
|---|---|---|
| format | u8 = 1 | |
| hosts | u16 count, strings at most 253 | Host names served, in ascending byte order without repeats: lower-case labels of 1 to 63 `[a-z0-9-]` with no leading or trailing `-` (IDNA A-labels are such labels); a wildcard only as a whole left label (`*.example.org`), never alone. |
| durability | u8 | The upload default (spec 5.2), never lower: 1 `replicated`, 2 `durable`, 3 `persisted` (one copy, the cluster design's one-node level); Aonbharr's own values, not Dagda's. |
| entries max | u64 | The bound on paths (spec 5.1, G5). |
| upload max | u64 | The largest upload, at most one extent until G1. |
| cache | u8 flags, u32 | The entry's cache layout; the default for entries that inherit, so it never inherits itself. |
| index | string, at most 255 | The index name, one path segment in normal form (not `.` or `..`), default `index.html`; empty turns the index rule off. |
| upload keys | u16 count; each: id string, verifier raw 32, scope string at most 1024 | Aonbharr's own keys until L1, in ascending id order without repeats. The id has the tenant id's grammar. The verifier is an HMAC-SHA256 (Dannan's `hmac_sha256`) under the key of a label and the tenant's and key's ids, never the key ("Upload keys"); a key is a `Secret` from the moment it is read. The scope is one path prefix in normal form, matched at segment boundaries as Lugh's `may()` will match L1's. |

As with the entry, each record has exactly one encoding (hence the
orders), `encode()` refuses what `decode()` would, and a fuzz target
checks it.

- A host claimed by two tenants is served by neither: the load names
  both tenants and the host in Status and logs, and readiness stays down
  for that host until one record changes. That is deterministic on every
  node, which a last-writer rule over two different keys would not be.
- Certificates are not in the record: Step 3 keeps them, per spec 5.8.

## Reads, writes and bounds

- **Lookup** (GET, HEAD): Host to tenant from the loaded records, then
  `get(paths space, key)` at the current view, on the control class with a
  deadline (law and discipline cited when written). Nothing found is 404;
  a tombstone is 404 too (410 would need a guarantee the window cannot
  give).
- **The index rule** (as Apache's `mod_dir`, nginx, Caddy and S3 website
  hosting do): a path ending in `/` that holds no entry is served from
  `<path><index>`. A path not ending in `/` that holds no entry, where
  `<path>/<index>` holds one, answers 301 to `<path>/` with the query kept.
  Only a miss costs the second lookup. No directory is ever listed.
- **Scopes** (Aonbharr's keys now, Lugh's L1 path scopes later): a scope
  covers a path equal to it, or one beneath it at a segment boundary
  (`/a/b` covers `/a/b`, `/a/b/`, `/a/b/c`, never `/a/bc`; `/docs/`
  never covers `/docs`), compared byte for byte in normal form. L1's
  `may()` is the same rule (Lugh, 2026-12-07). A granted L1 prefix not in
  normal form can match nothing: Aonbharr logs it WARN when it reads the
  grant, and Lugh's tools write normal-form prefixes.
- **Upload** (rewritten 2026-12-10 to Dagda's answer, from its reading of
  the 0.8.3 code; no test there covers the interleaving): spool and
  SHA-256 the body (its digest checked), write the object at the asked
  durability, then commit one put with the entry and its ref. Answer only
  after both, with both evidences and the entry's version.
  - No claim of ours: Dagda's claims have no release call, and one under
    an origin of our own would never go. The write sends the bytes to each
    node it counts, even one that holds them, which resets that copy's
    age, and the sweep keeps any copy younger than the domain's
    `garbage_grace` (30 days unless set, never under the collector's
    `retry_window`, 5 minutes unless set). So the commit must follow the
    write well within that: the whole write-and-commit step has one
    deadline, far below 5 minutes, and an upload that passes it starts
    again from the spool or fails.
  - So no entry is ever committed for an object not written just before,
    and Aonbharr never sets `garbage_grace`. Dagda's known gap (its
    reading; every release up to 0.8.4, its fix not yet gated for 0.8.5) is
    a sweep that began before the head arrived there, or that took its
    list as current beside another head of the same generation, deleting
    a copy unused for longer than the grace. What no release closes is a
    head that has not reached the sweeping node at all. Every try of
    an upload writes the bytes again, which makes each copy it reaches
    young, so it does not meet that. A copy or rename of a path, if one is
    ever added, would name bytes without writing them, and would.
  - A commit that does not finish, with no conflict, is answered by
    writing the object again and committing again, a bounded number of
    times, whatever its `why`: 0.8.2 has no typed reason (Dagda plans
    one), and text is never matched. Writing the same bytes twice is
    harmless. When `mutation.stopped` is true, or we are stopping, give up.
  - A commit that did not finish may have landed all the same, so the
    second try carries the condition of the first: the version the path
    held when the first was judged, or none. Where the path has changed
    since, nothing is written. The upload is answered as made only if the
    record found carries its own upload id; equal content is not enough.
    That record may be the first commit, short of a majority and standing on
    this node alone, so it is written again as it is, expecting the version it stands
    at, and the upload is answered by that commit.
    Anything else found, a DELETE included, is a 503 and stays as it is.
  - A commit may be accepted with fewer copies than the write named, when
    a holder has gone down since; repair restores them. The answer gives
    the write's evidence as the write's, not as a count at the commit.
  - A failure after the write leaves an object never named. If no node
    ever claimed it, Dagda 0.8.2 never frees it. So everything that can
    refuse an upload (its key, path, length, digest, the entry bound)
    refuses it before the write, and what is left is a fault of the store
    or a crash between the two. Freeing those is the staged hold's, and
    nothing is cleaned up here: Aonbharr runs no collector, sweep or
    deletion pass of its own (Tom, 2026-12-07, relayed by Dagda).
- **The digest sent with an upload** (`serve/digest.{h,cpp}`): the SHA-256
  of `Content-Digest` (RFC 9530) or of the older `Digest` (RFC 3230),
  which must agree when both are there. Other algorithms are read past. A
  field that is not what its RFC says is a 400, never ignored: a client
  that got its check wrong is told.
- **The spool** (`serve/spool.{h,cpp}`, designed 2026-12-10): where a body
  waits until all of it is here, so a slow client holds disk and one
  piece, not an extent of memory.
  - An upload's length is required, so its whole length is taken from the
    bounds (one per principal, one overall) before its first byte is read,
    and no upload fails half way because another came. Past the
    principal's bound it is refused 429, past the overall one 503, both
    with `Retry-After`; one longer than the principal's whole bound is
    413. A body takes at least 4 KiB, so tiny ones cannot hold files open
    past the bounds.
  - Its file is made and its name removed at once, the file staying open:
    it goes when the upload does, however the process ends. A crash
    between the two leaves a name, so the directory is emptied at start
    and what was removed is counted (discipline 3). Only names the spool
    makes are removed: any other stops the start, so a directory set
    wrongly is never wiped. Nothing is admitted until it is emptied.
  - Disk work and hashing run on the node's `WorkerPool` as foreground
    work, one operation of an upload at a time, each with a deadline;
    the next piece of the body is asked for only when the last is
    written. Nothing is synced: a spool is not kept over a crash.
  - The object is written by `Objects::write` naming its id, which checks
    the bytes again, so a spool the disk corrupted is refused there.
- **Upload keys** (`serve/upload_key.{h,cpp}`, 2026-12-10), until L1: a
  bearer token `<key id>.<secret>`, the secret 32 random bytes in
  canonical base64url.
  - The verifier is the HMAC of a label, the tenant's id and the key's id
    under the secret, so one copied to another tenant or id opens nothing.
    The secret is random, so no slow hash is needed.
  - No token is a 401 with no error code, more than one Authorization or a
    Bearer without one token a 400, a token that opens nothing a 401 alike
    for an unknown id and a wrong secret, and a path outside the key's
    scope a 403 (RFC 6750 3.1).
  - The uploader's principal in the entry is `key:<id>`. The spool's is
    `<tenant>/key:<id>`, as ids are a tenant's own: otherwise two tenants'
    keys of one name would share one bound.
- **The PUT** (`serve/uploads.{h,cpp}`, designed 2026-12-10, not written).
  Everything below refuses before the body is read, so a client that sent
  `Expect: 100-continue` never sends it.
  - In order: the Host and path as for a GET; the key; a conditional field
    (501, Decisions); `Content-Range` (400, RFC 9110 9.3.4);
    `Content-Encoding`, which an entry cannot record (415); neither
    `Content-Length` nor a body sent in chunks (411), or both (400); a length past the tenant's upload max or one
    extent (413); a bad digest field or media type (400); the tenant's
    space not writable yet (503) or at its bound with the path new (507);
    then the spool's own refusals.
  - The media type is the request's `Content-Type`, and
    `application/octet-stream` without one. The cache policy is inherited,
    and the entry is for everyone.
  - The conditional fields refused are If-Match, If-None-Match and
    If-Unmodified-Since. If-Modified-Since is ignored, as RFC 9110 13.1.3
    requires for a method that is not GET or HEAD.
  - Once the body is whole and its digest agrees (400 if not), no write or
    commit begins past 45 s; a commit has the namespace's own 10 s, and the
    route's idle bound is 60 s, so a slow store is answered and not cut
    off. At most 3 tries, and only an unfinished commit is tried again: a
    write that did not reach its copies is a 503, and the client's to repeat.
  - An object is in memory only while it is written, at most 4 at once
    (law 4). The uploads behind them wait in order, on disk and within the
    spool's bounds, and one that waited past its deadline is a 503.
  - The answer is 201 for a new path and 200 for one replaced, which the
    namespace's put reports as its commit found the path, with the ETag
    and a JSON body: path, length, SHA-256, the entry's version, and the
    copies the write reports.
- **Delete**: a remove of the key; its evidence is the answer, a 200 whether
  or not the path held an entry, so that a client repeating one whose answer
  it lost is not told 404. The same Host, path, key and conditional checks
  come first.
- **Listing** (the API): `list` by prefix, paged, the operation bound and
  deadline from configuration; the cursor is Dagda's `page.next`, opaque.
- **The entry bound** is checked against this node's count of live keys,
  kept from the loaded head plus `changed()`. Two nodes can each admit the
  last path at once, so the bound can be passed by the writes in flight
  between convergences: it is a guard on G5's figure, not a quota.

## The tenant loader

The first component that talks to Dagda. It reaches the store through
`dagda::Context`, injected from the composition root (Tom, 2026-12-07),
and uses only the asynchronous forms. It is `names::TenantLoader`,
constructed with the context, the executor it runs on, a `TimeSource`, its
scoped logger (`aonbharr.tenants`), its options and a function told of
each new set of tenants.

- **Class of work: control** (law 1). The records are what admits every
  request, so the loader runs on the control executor the root passes,
  and every call it makes has the deadline from its options.
- **One strand.** Its state is touched only on a strand over that
  executor; Dagda's completions and watch notices are posted there. The
  published snapshot, `Tenants` (the head it was read at, the records by
  id, the `HostTable`, and the records refused with why), is immutable
  and read by request threads through `current()` under one lock.
- **Start.** Open `aonbharr.tenants` with `defaults()`, place the watch
  (before any read, so no move is missed), make a converged head read
  (a node that has just opened a space holds no head until a read stands
  on one), then list from the start at the current view, paging on with
  `list_at` at the head the first page named. Only a whole load is
  published: never a mix of two heads.
- **Following.** Each notice moves a target to its `after`; a notice
  whose generation is not past the loaded head's is already in the load.
  When nothing is in flight and the target is past the loaded head,
  `changed(loaded, target)` is paged and applied to a copy, which is
  published whole. Notices arriving meanwhile only move the target, so a
  burst of moves costs one catch-up, not one each.
- **A record that will not decode, or a key that is not a tenant id,** is
  refused, not fatal (discipline 3): the tenant is not served, its hosts
  claim nothing, and the record is listed in `refused` and logged WARN
  when it first appears. Conflicting hosts are logged WARN when the set of
  conflicts changes, and are in the snapshot's `HostTable`.
- **Failures** (a call unfinished or past its deadline) are retried by
  Dannan's one work-item policy, `sched::RetryPolicy::unbounded` (1 s
  doubling to 300 s, never parked: nothing else would load the tenants),
  waited through Dannan's `TimeWait` on the injected time, never a sleep
  (discipline 2). A `changed()` that cannot be answered (the loaded head
  no longer held here) is not retried: the loader loads again from the
  start (discipline 1, re-derive). The loader's state (opening, loading,
  loaded, retrying, over its bound), the failures in a row and the last
  reason are readable for Status; the previous snapshot stays in force
  while it retries, and a WARN is logged on the first failure of a run
  and INFO on recovery.
- **Bounds** (law 4, discipline 5). Pages of `page_operations` (256)
  keys. At most `tenants.bytes` (256 MiB, an operator setting) of keys and
  values, and no count of tenants: a load or catch-up that would pass it is abandoned, the earlier snapshot kept, the state "over
  its bound" logged ERROR, and the next notice tries again; no timer,
  since only a change to the records can cure it.
- **Lifecycle.** The root starts it once the store is open and stops it
  before the store stops: `stop()` withdraws the watch, cancels a pending
  retry, and drops any completion still to come. It never stops the
  context it was handed.
- **Readiness.** The root holds the check `aonbharr.tenants` not ready
  until the first publish, and not ready again while the loader is over
  its bound. Retrying with an earlier snapshot in force stays ready.
- **One open per node.** Dagda opens a register space once on a node and
  refuses a second open ("open already"), and an open that outlived its
  deadline may still have landed. So a refused open is not the last word:
  Dagda places a watch only on a space open here, so a component whose
  open is refused tries the watch, and takes the space as open if it is
  placed; otherwise the open failed and is retried. A later writer of the
  records on the same node (the admin API) may therefore open the space
  before or after the loader, or reach it by `heads().id_of(tenants_space)`.

## The namespace component

`names::Namespace`, one per node, built like the loader (the context, an
executor, a `TimeSource`, its scoped logger `aonbharr.names`, its options)
and handed each `Tenants` snapshot by the root. Class of work: control
(law 1), as a lookup admits or refuses a request.

- **A tenant's space** goes through: its turn, open, watch, converged head
  read (from here lookups and listings are answered), a whole count of its
  live paths (from here puts are too), then following. At most
  `opening_max` (8) spaces open or count whole at once (law 4); one that
  fails gives its turn up and retries by the loader's policy, still
  serving if it was.
- **Freshness.** A plain `get` answers from the view the last head read
  left on this node; nothing in Dagda's 0.8.2 contract says a peer's commit
  moves that view by itself. So a watch notice costs a `local` head read,
  which asks no peer, then `changed()` from the counted head. A burst of
  notices costs one pass. A `changed()` that cannot be answered is counted
  again whole (discipline 1).
- **The count** moves by live(after) minus live(before), live meaning
  neither a tombstone nor expired. Only the number is kept, never the keys.
- **A put** reads its path first. A path already live takes no place; a new
  one takes a place before its commit, held until a count at or past the
  commit's generation takes it in, so puts at once through one node cannot
  pass the bound together. A commit that did not finish may stand on this
  node, where a GET finds it, or yet land: the
  answer is `unfinished`, and the uploader keeps its claim on the object.
- **A removed tenant**: its watch and retry are withdrawn, completions
  still to come no longer count, and the space's id is kept. If the tenant
  returns, the space is watched, read and counted again, never reopened.
- **A register that is not an entry**, or whose refs are not exactly its
  entry's objects, is `refused` with why, never served and never absent.
- **Every operation** has one deadline over all its store calls, and its
  completion is posted to the caller's executor exactly once, answering
  `unavailable` once the namespace is stopped.
- **Lifecycle.** The root stops the loader, then the namespace, then the
  store.

## Serving an entry

`aonbharr/serve/files.{h,cpp}` (2026-12-10): GET and HEAD of a whole entry.

- Files has the reads of objects (`serve/object_reads.h`, a port over Dagda's
  store), the namespace, a function giving the
  tenants in force, an executor and a logger, and adds its two routes to
  Dannan's router. The namespace and the store are called with its lock
  held after a check that it has not stopped, so neither is touched once
  `stop()` has returned; neither call waits, so the hold is brief.
- A found entry is 200 with its media type, its length, a strong ETag (the
  content id in hex, quoted) and Cache-Control from its policy, or the
  tenant's when it inherits; no directive set, no field.
- A HEAD reads nothing from the store, so it can say 200 for an entry
  whose object a GET then cannot read. A GET reads the object whole (one
  extent until G1) and writes it in pieces of at most 256 KiB, the next
  once the client has taken the last. D3's source replaces this.
- 400 for a Host missing or repeated, on HTTP/1.0 too, since without one no
  tenant is named; 421 for a Host no tenant owns (RFC 9110 15.5.20), a
  malformed one included; 400 for a path with no normal form.
- 401 with `WWW-Authenticate: Bearer realm="aonbharr"` (RFC 6750 3 asks for
  a parameter at least) for an entry not for everyone, until sign-in is
  there to admit anyone.
- 503 with `Retry-After: 1` before the tenants are loaded, once stopped,
  when a lookup or a read is not answered in time, and when no node
  present holds the object: one that is away may. 500, logged as an
  error, for a register that is not an entry, an object whose length is
  not the entry's, and an object the store says no member holds any more
  (`named_and_gone`, which Dagda does not say yet).
- The read's deadline is 15 s: with the lookup's 10 s it stays under the
  route's idle bound of 30 s, so a slow store is a 503 and not a closed
  connection.
- Not here, because they are Dannan's: Last-Modified and conditionals
  (D2), ranges (D1), content coding (D5).

## Operating: the two servers, readiness, drain, logs

Designed 2026-12-10. It is what the root needs before it may have a
listener. The checks, the listing, the settings and the drain are written,
and the spool is in the root; the servers and the log are not.

- **Two servers, two sets of listeners.** The files server carries GET,
  HEAD, PUT and DELETE of a tenant's paths and nothing else. The operations
  server carries `/health` and `/api/v1/`. On one server either would take
  those paths from every tenant: Dannan's core answers `/health` itself
  when it is given the readiness, so the files server is given none.
- **Settings**: `operations.listen.*` (127.0.0.1, port 8443) and `operations.tls.*`
  beside `https.*`; `spool.path` (`spool` under the node's state),
  `spool.limit` (1 GiB) and `spool.principal_limit` (256 MiB), neither under
  one extent, as an upload of one would then never be admitted.
- **TLS on both**: 1.3, the group X25519MLKEM768 and the signature
  ML-DSA-65, nothing else and no setting to widen it until Step 3's two
  relaxations. The names are in one place here, until Dannan's suite can be
  linked and states them (the plan, Decisions).
- **`/api/v1/` in Step 2** is the listing of a tenant's paths, under one of
  its keys and within that key's scope, and the OpenAPI document that
  describes it (`/api/v1/openapi.json`). Editing tenants and reading Status
  need an operator, whom only Lugh's sign-in names (Step 4).
- **The listing**: `GET /api/v1/tenants/{tenant}/paths?under=&after=`.
  - `under` is a directory's path ending in `/`, normalised as a request's
    path is, `/` when not given. The key's scope must cover it, or it is a
    403; a bare prefix is refused, as `/site` would reach `/sites`.
  - `after` is a page's `next`: the namespace's cursor in base64url, opaque
    to the client, decoded strictly, bounded, and a 400 unless it is a key
    under `under`. It is a parser of untrusted bytes, with a fuzz target.
  - A name not known, or given twice, is a 400. A tenant not there is the
    401 of a key that opens nothing. 503 with Retry-After while the tenants
    or the tenant's paths cannot be read.
  - A page is JSON: `tenant`, `under`, `paths`, and `next` unless the listing
    is whole; it may hold fewer paths than the page size, or none, and still
    have a `next`. Each path has its length, SHA-256, media type, modified
    time, access, principal and version; one whose register holds no
    readable entry has its version and `unreadable`, the reason.
- **Readiness: `aonbharr.paths`**, beside `aonbharr.tenants`. Not ready from
  the start until every tenant followed can be read here. After that, a
  tenant that cannot be read is degraded, not not-ready: a tenant added is
  opened by every node at once, and not-ready everywhere would take every
  node out of DNS for all the others. The component
  telling of it is the namespace, which gains an observer as the loader
  has; nothing polls `states()`.
- **Readiness: `aonbharr.uploads`** is degraded while the spool takes
  nothing: the node still serves files. It takes nothing until its directory
  has been emptied, which is tried again, 1 s to 60 s apart, until it ends:
  a disk put right needs no restart. A spool that is only full is not
  degraded; its uploads are answered by the bounds.
- **`aonbharr.serve`** goes ready when the listeners are up, and is what
  holds the node not ready today.
- **Status**: what each part's observer is told is also published on the
  node's `status::Surface`, by three functions that keep nothing
  (`node/status`), at each change; nothing polls. Reading it is Step 4's.
  - `aonbharr.tenants.*`: the loader's phase, its failures in a row and why;
    of the snapshot in force, its generation, how many tenants are loaded,
    refused and in conflict over a host, with the first few refused and the
    first few conflicts named (the host and both tenants).
  - `aonbharr.paths.*`: how many tenants are followed, readable, writable and
    retrying, their live paths in all, and the first that cannot be read and
    why.
  - `aonbharr.uploads.*`: whether uploads are taken, and why not.
  - No key is made from a tenant's id, so that the surface stays bounded
    whatever the tenants (law 4). How full the spool is has no event to
    publish it at, and waits for Step 4, which can ask for it when read.
- **Drain**, in order: Dannan's program helper marks the node draining; the
  files server stops accepting; the uploads stop at once after it, so each
  upload not yet acknowledged is answered 503 (spec 5.9) and not cut off,
  one whose client has still to send the rest of its body included, which
  would otherwise hold the node to the routes' idle bound;
  downloads go on until they end or the drain deadline passes; then files,
  the namespace's loader, the namespace, the spool and the store, the
  reverse of their making. The operations server stops last of the two, so
  `/health` says draining until the files server has finished. The order is
  one function (`serve/drain`), so that it is proved without the root. A
  drain left at its deadline still has its end to come, which would stop an
  operations server by then destroyed. Dannan's helper owns the io context
  and gives the root no step after its threads have ended, so the root has to
  destroy both servers while the loop runs: `drain` therefore holds the
  operations server weakly, and does nothing when it is gone. The root's stop
  is, for each server, its `stop()`, its listener's `stop()` (which cuts what
  the drain left), then the server and then the listener destroyed; after both
  come the uploads, the files and the paths API, then the rest.
- **The access log** is one record for each exchange once it has ended: the
  time, the client, the method, the path without its query, the status, the
  bytes sent, how long it took, the tenant and the principal. Only Dannan's
  core knows the status and bytes that went, and it answers some requests
  itself (408, 413, 431, 503), so it has to come from there (D13). It goes
  through an `AsyncSink` of its own, bounded, which drops and counts and
  never holds an exchange back (law 4). The journal rotates it.

## The first tenants: `aonbharrd add-tenant`

Designed 2026-12-10. Tom: until Lugh's sign-in exists, a command
run as root on a node writes a tenant and prints its upload key once.

- **It runs as the service's user**, which root becomes for it: `runuser -u
  aonbharr -- aonbharrd add-tenant ...`. The daemon does not run as root, so
  a 0600 file root had written would be one it could never read, after the key
  had been printed as good. The command refuses, before it makes a key, when
  its effective user does not own the state directory.

- **The command cannot reach the store.** Dannan's program helper runs a
  command word before any node starts, and a second node could not share the
  daemon's identity, port or state. So the command leaves the record for the
  daemon, and the daemon writes it: no new listener, and no credential for one.
- **The command** takes the tenant's id, its hosts and its bounds, makes one
  upload key of scope `/` from Dannan's random bytes, and writes the record
  (format 1, `encode()`) to `tenants.d/<id>` under the node's state: a
  temporary name, synced, then renamed, 0600 in a directory of 0700. Only
  then does it print the key. The file holds the verifier, never the key. It
  refuses a name already waiting there.
- **The daemon** takes the directory up once the store is open, and again on
  a reload (`systemctl reload aonbharrd`, Dannan's `on_reload`); it does not
  poll. Each name must be a tenant id and each file at most
  `tenant_max_bytes` and one format 1 record (`decode_tenant()`, already
  fuzzed); any other is left where it is and logged WARN, by name only.
- **It creates and never replaces, and needs every member** (2026-12-11).
  It takes the lease for changes, then asks every member of the agreed roster
  what it holds of the id ("Changing a tenant"). It writes only when all answer
  and none holds a record; otherwise nothing is written and the file waits,
  one log line naming who did not answer. It never keeps the node from starting
  or from serving the tenants it has. The lease only puts two nodes' writes in
  order; the members' answers, before the write and after it, are what
  protects.
- **An id is never used again.** Retiring a tenant empties its record and never
  removes it, and the record stays for good. A file for an id that has one, in
  use or retired, changes nothing and is left, logged WARN.
- **The file goes only once every member holds the record**, and only then is
  the tenant said to be added. Until then the log says that it is not known and
  names who did not say; the file is taken up again by the one work-item
  policy, 1 s to 60 s apart. Writing the same record twice is harmless.
- The limit is Dannan's: a node first started during a split knows only the
  members it has met. Join a node to a whole cluster.
- The loader then sees the register move, as for any other change: nothing
  else tells it.
- **A file whose removal failed** is told from a second request for the same
  id by its record: equal to the one the register holds, it is removed;
  different, it is left and logged WARN.
- **The command's arguments are settings**, as a command word is given
  nothing else: `tenant.id`, `tenant.hosts`, `tenant.entries_max`,
  `tenant.upload_max`, and `tenant.key`, the key's id, `first` unless given.
  The two bounds have no default: a bound of nothing refuses every upload,
  and no record can be edited until Step 4.

## A single-page app: fallback, headers, caching

Designed and built 2026-12-11. The first user is an admin console of static
files. Tom decided what each part does ("Decided by Tom (2026-12-11)"); the
coordinator accepted the formats with five changes, which are in the text.

**The tenant record, format 2.** Format 1 with the fields below after `index`,
before the upload keys; still at most 16 KiB, and one encoding for each
record. Format 1 is then refused: no tenant exists outside the tests.

| Field | Encoding | Meaning |
|---|---|---|
| fallback | string, at most the longest path | The file that answers for a path with no entry: a path in normal form, not ending in `/`. Empty, the default: none. |
| fallback except | u16 count, strings at most 1024 | Path prefixes the fallback leaves at 404, in normal form, ascending, without repeats; matched as a scope is. None unless there is a fallback. |
| headers | u8 count; each: u8 name, string 1 to 4096 | Security headers, by code, ascending, without repeats. An unknown code is refused, and so are names and values past 8 KiB together. |

The entry is not changed by these.

**The fallback** comes last in a lookup:

- The path itself, then the index rule (its 301 included), then, if neither
  found anything and no excepted prefix covers the path, the fallback. It is
  answered with 200 at the address asked for, with the fallback entry's own
  type, ETag, caching and access. All of it is within the lookup's one
  deadline of 10 s.
- The fallback's own path holding nothing is a 404: a tenant may name a file
  before it is uploaded. No fallback is taken for a register that cannot be
  read (500) or a lookup not answered (503), which would hide a fault behind
  a page.
- GET and HEAD only. `/assets/` as an exception covers all beneath it, so a
  missing script is a 404 and not a page of HTML.

**The headers** are a fixed list: 1 Content-Security-Policy,
2 Content-Security-Policy-Report-Only, 3 X-Content-Type-Options,
4 Referrer-Policy, 5 Permissions-Policy, 6 X-Frame-Options,
7 Strict-Transport-Security, 8 Cross-Origin-Opener-Policy,
9 Cross-Origin-Embedder-Policy, 10 Cross-Origin-Resource-Policy.

- A value is printable ASCII with no space at either end, so it can carry no
  line end; X-Content-Type-Options is `nosniff` alone (its one value). What a
  policy says is not checked: the browser is its judge.
- The bound of 8 KiB is on all of them together, as `name: value` and its
  line end. A proxy in front holds a whole response head in one buffer
  (HAProxy's is 16 KiB unless set), and answers 502 for one past it.
- They go on every answer Aonbharr makes once the Host has named the tenant:
  the fallback, errors, redirects and uploads' answers included. The answers
  Dannan's core makes itself (408, 431) are before that and carry none,
  nor do the API's, whose routes name the tenant in the path.
- CORS is not here: it comes from Dannan's HTTP core.

**Cache-Control on an upload** fills the entry's policy, which has the room:

- `no-store`, `no-cache`, `immutable` and `max-age` in seconds, read as RFC
  9111 5.2 has it: names in any case, the fields of several lines joined,
  `max-age` as a token or quoted. Without the field, or with nothing in it,
  the entry inherits the tenant's policy as now.
- Any other directive, one given twice, or a set the entry cannot hold is a
  400 that names it: nothing is dropped in silence. `public` is refused too.
  It matters only to a request with Authorization, so
  `max-age=31536000, immutable` says the same for a file open to everyone.
- A parser of untrusted bytes, so bounded and with a fuzz target.

**Changing a tenant: `aonbharrd set-tenant`.** It is run, and refuses, as
`add-tenant` does, and takes the same settings, which `add-tenant` gains as
optional ones: `tenant.fallback`, `tenant.fallback_except`, `tenant.cache` (in
Cache-Control's syntax) and one setting for each header. Hosts, bounds and
keys still wait for Step 4.

- Only what is named changes; an empty value clears it. Clearing the
  fallback clears its exceptions, which a record may not have alone. So a new content
  policy is one argument, and the rest need not be known.
- The command cannot read the store, so it leaves a change and not a record:
  `tenants.d/<id>.change`, a name no tenant id can have. Format 1: u8 format;
  i64 when it was left, in seconds since the epoch; u8 count; each a u8 field
  and its value in the record's encoding, ascending by field, without repeats.
  Fields: 1 fallback, 2 its exceptions, 3 cache, 4 the base (u64 stamp and the
  16-byte writer's id of the record the change was begun on; the daemon's, never
  the command's), and 16 plus the header's code for a header, whose empty string
  takes it away. A change of nothing, or of a base alone, is refused.
  At most 16 KiB, decoded strictly, fuzzed. The command refuses what it can
  see alone to be past a bound.
- One change waits for a tenant. The command refuses, naming the file, while
  one is there, and makes the final name exclusively, never by a rename that
  would replace one. The daemon removes the file only if it still holds what
  was applied, so a second change is never removed unread.
- The command says the change is left for the daemon and is applied at a
  reload, never that the tenant is changed. The journal has the result.
- The daemon takes it up where it takes up the new tenants: once the tenants
  can be read and on a reload, under a lease, so that changes on two nodes are
  made one after the other. The whole record is written back, so an old base
  would undo a peer's change and could bring back a withdrawn key; and a write
  is finished when its writer alone holds it. So:
  - every member of the agreed roster is asked what it holds (a read-only
    question between our nodes: the record's version and digest and a digest of
    the member's agreed roster, each member caught up with its peers first;
    one that is not names the peers it lags, alive and ahead, which repair
    brings it level with, or else those it did not hear from, which says
    nothing of the data, and the log carries the names; answer format 2).
    Unless all answer, agree on the roster and hold one record, nothing is
    written, the log names who does not, and the file waits and is tried again;
  - the version read goes into the file, synced, before the record is written,
    on condition that it is still the one there;
  - every member is asked again, and only when all hold the new record is the
    tenant changed and the file removed. Until then the log says that it is not
    known, and names who did not say;
  - a change found begun is made again only to the version it was begun on. If
    the record is another's by then and does not hold it, the file is left and
    the fields that differ are named, never their values.
- No such tenant, a record that cannot be read, or a result past a record's
  size (`tenant_max_bytes`): the file is left and logged WARN, by name only.
  A change applied is logged with
  the names of the fields, never their values, and how long it had waited: one
  left on a node that was down can land over newer settings. The guide says to
  remove a file that is no longer wanted.
- The limit: Dagda's condition on a register is per node until G3, and a lease
  is lost by a holder not heard for ten minutes. One that stood still that long
  between its read and its write, and writes before its node has heard of a
  change made meanwhile, undoes it. So one change is made at a time.

**Not in this**: switching a whole set of files at once. Until then the order
is the uploader's: new assets, then the headers and configuration, then the
fallback file; old assets go a day or more later. A browser's 304 waits for
D3: until then `no-cache` fetches the file again, whole.

**For the guide**: Strict-Transport-Security with `includeSubDomains` or
`preload` binds every other site under the name, and browsers keep it; a proxy
in front must not set the same headers again; `/.well-known/` is best left at
404 beside `/assets/`.

**Proofs**, each a test first: the fallback at a deep path, at one with a dot,
with a query, at `/`; an excepted prefix; a fallback not there; the 301 before
it; a fault not hidden; each header on each kind of answer; each refusal of
each field; every Cache-Control directive, and its refusals; a change applied,
repeated, refused, and one interrupted before its file is removed; headers
past 8 KiB together refused by `encode()`, `decode_tenant()` and the command; a
base that is behind its peers; a second change left while the first is
applied; a change's age in the log.

## Two records for one tenant

Proposed 2026-12-24, for Dagda 0.9.0, read on its `feature/keep-both`. The
tenants' half is written on our `feature/keep-both`, and not yet compiled. Tom's rule is that the
tenants' space keeps both of two records written on the two sides of a split,
and that an administrator settles them.

**Options by name.** `register_options()` splits in two, both with `majority`:
the paths' spaces ask for `later_write_wins`, the tenants' for `keep_both`.

**What is served while two stand.**

- A retired record beats any other.
- Otherwise the settings are those of the greatest register, and the upload
  keys only those that every register holds, so that a key withdrawn on one
  side stays withdrawn. A key added on one side does not work until the settle.
- Each node logs WARN once for the tenant, by id and count, never a value, and
  Status names it. A register that will not decode refuses the tenant, as now.

**What names an entry.** A register's version no longer does, since the key may
hold more. The entry's digest is SHA-256 over its registers' tokens
(`RegisterMap::token`), ascending. It takes the version's place in three:

- the witness's answer, `HeldTenant` (format 4), so that members agree only when
  they hold the same registers;
- the change's base (format 4), so that a change found begun is made again only
  to the entry it was begun on;
- the admin API's ETag and If-Match, which cover every register shown.

Members that hold the same head give the same tokens, and `adopted` is left
out of one on purpose (Dagda, 2026-12-24). They can differ between two reforms,
when a member that has merged keeps a register under the reform's dot: that is
lag, so a mismatch reads as not yet converged and is tried again. A change's
base or an If-Match may be refused across a reform though nothing else changed,
which is safe. Dagda's other case, a register near its expiry, does not reach a
tenant's record, which has none. The proofs still hold it on real members.

**The settle.**

- `replace` writes with `RegisterExpect::settling`, naming every token the ask
  read; `create` stays on `absent()`. With one register that is the conditional
  write there is now.
- `judge` and `prepare` hold a change to be made only when its fields are met
  and the entry holds one register: a change that asks for what is served
  already still settles.
- The base is the served record as above, so a settle never brings back a
  withdrawn key.
- A tenant any of whose records is retired never becomes live again, by a settle
  or by a change of a single retired record. The second is new: `set-tenant`
  could give a retired tenant hosts before.
- Two live records with no hosts and no key in common would settle to the shape
  of a retired one. Such a settle is refused unless the change names a host.
- Both are one pure check on the entry and the wanted record
  (`why_not_written`, `names/tenant_entry.h`), asked before anything is written.

**What a commit's evidence means.** `form_not_read`, and `refused`, are not
made: the file stays and is retried. `short_of_majority` stands on this node
and may yet reach the others: the members are asked again, and if they do not
all hold it the outcome is unknown, with `held`, `needed` and `members` for the
caller. `may_land` and `stopped` are unknown at once, so that one round never
writes twice. A removal beside a record is no entry: the loader and the witness
refuse it by name.

**Proofs**, each a test first: two records made on the two sides of a split are
both held after the heal; a retired one wins in either order; a key withdrawn
on one side is refused while two stand and after the settle; members holding
different registers do not agree; a change found begun on two registers is not
made to one; a change that asks for what is served settles; a settle that names
one of two is refused; `form_not_read` keeps the file; each format's strict
decoding, fuzzed.

## Response headers by name

Tom, 2026-12-13: keep the ten, and let a tenant add other response headers by
name, with a refusal list for those that would break HTTP. This replaces the
headers of record format 2 and the header fields of change format 1.

**The tenant record, format 3.** Format 2 with the headers field changed;
format 2 is then refused (no tenant exists outside the tests).

| Field | Encoding | Meaning |
|---|---|---|
| headers | u16 count; each: string name 1 to 64, string value 1 to 4096 | Response headers by name, ascending by name, without repeats. Names and values past 8 KiB together are refused. |

- A name is an RFC 9110 5.1 token in lower case (field names are compared
  without case; HTTP/2 and 3 send them in lower case). The commands take any
  case and store lower case.
- The value rule is the one above: printable ASCII, no space at either end;
  `x-content-type-options` is `nosniff` alone.
- Refused, because HTTP, Aonbharr or Dannan answer for them, or because they
  would change how the answer is framed, cached, validated, redirected or
  authorised: `accept-ranges`, `age`, `allow`, `alt-svc`, `alt-used`,
  `authorization`, `cache-control`, `connection`, `content-disposition`,
  `content-encoding`, `content-language`, `content-length`,
  `content-location`, `content-md5`, `content-range`, `content-type`,
  `content-digest`, `cookie`, `date`, `digest`, `etag`, `expect`, `expires`,
  `host`, `http2-settings`, `keep-alive`, `last-modified`, `location`,
  `pragma`, `range`, `repr-digest`, `retry-after`, `server`, `set-cookie`,
  `set-cookie2`, `te`, `trailer`, `transfer-encoding`, `upgrade`, `vary`,
  `want-content-digest`, `want-digest`, `want-repr-digest`,
  `www-authenticate`; and every name beginning `proxy-`,
  `access-control-` (CORS is Dannan's) or `sec-`. Anything else is the
  tenant's, and what it says is the browser's to judge.

**The change, format 2.** Format 1 with the header fields replaced by one
field, 16: u16 count; each a name and a value as in the record, ascending by
name, without repeats; an empty value takes the header away. Fields past 16
are refused, and so is format 1.

**The change, format 3** (the admin API's PUT, `2026-12-14-admin-api.md`).
Format 2 with five fields between the base (4) and the headers (16): 5
hosts, u16 count then each a string, in place of those held; 6 durability,
u8 (replicated 1, durable 2); 7 `entries_max`, u64; 8 `upload_max`, u64; 9
index, a string, empty for no index rule. The record's own rules judge
each (hosts in order, without repeats, in the grammar; the index one
segment). Fields 10 to 15 and past 16 are refused, and so are formats 1
and 2. The keys stay out of the change: they are added and removed only by
their own commands. `set-tenant` may now take hosts, bounds and the index.

**The commands** keep one setting for each of the ten (`tenant.<name>`, `_`
for `-`) and gain `tenant.headers`: a list of `Name: value`, from YAML or the
repeated flag `--tenant-headers`, never from a variable (a value may hold a
comma or a space). `Name:` alone takes the header away in `set-tenant`. A
name given twice, or both by its own setting and in the list, is refused.

**Proofs**, each a test first: a name of any token carried and served; each
refused name refused by `encode()`, `decode_tenant()`, the change and the
command; upper case, a non-token byte and a 65-byte name refused; names out of
order or repeated; the bound together; the change field round trips, takes a
header away and refuses format 1; the list setting, its refusals and the
clash with a header's own setting.

## Decided by Tom (2026-12-07)

1. **Index documents as the common servers do**: the per-tenant index
   name, default `index.html`, the 301 to add the slash, no listings.
   Built in Step 2.
2. **Last-Modified is the time the upload is accepted**, from the wall
   clock port, as S3 does; a client cannot set a validator.
3. **The entry bound is a per-node guard**, passable by the writes of one
   convergence interval; a cluster-wide count would cost every upload an
   agreement round.
4. **A tenant id is Aonbharr's own** (`[a-z0-9-]{1,63}`), not a Lugh group
   or app id; Lugh's path scopes `aonbharr:<action>:<tenant>/<prefix>`
   carry it as text Aonbharr checks (Lugh's recommendation, 2026-12-07,
   matching this note).

## Decided by Tom (2026-12-11)

1. **A fallback file for each tenant, with prefixes it leaves at 404**. It is
   configurable: a tenant may have none.
2. **Security headers are configured per tenant**, not per file.
3. **An upload sets its file's caching with Cache-Control**; without it the
   file takes the tenant's.
4. **Switching a whole set of files comes later**, once the console is live.
5. **A tenant is changed by an `aonbharrd` command**, as it is added, until
   Step 4; never by an upload key.

## The bounds, by the capability principle (2026-12-13)

Tom's capability principle (`CLAUDE.md`) makes nginx the reference for
files: a bound comes from the reference or from a protection it lacks, never
from our internals. The bounds earlier in this note that came from neither
are replaced as below; where a table above still gives the earlier figure,
this section wins.

| Bound | Was | Now | The reference's equivalent |
|---|---|---|---|
| A path in normal form | 4096 | Dagda's tree key bound (`path_max_bytes` is `TreeLimits{}.key_max_bytes`, 8192 today), following it | none: Dagda's own bound; a request's target is bound as nginx bounds it, below |
| An index name, a fallback exception, a key's scope | 255, 1024, 1024 | a path's | nginx: none of its own |
| A header's name and value | 64 and 4096, 8 KiB together | only the record's | nginx `add_header`: none; a proxy's head buffer is the operator's |
| The tenant record, the change, the entry | 16 KiB, 16 KiB, a few KiB | one register value (`RegisterMap::value_max_bytes`) | none: Dagda's own bound |
| The entry's text fields | 4096 | one register value, with the rest of the entry | none: Dagda's own bound; what an upload reads is bound as nginx bounds a line, below |
| A request's target, and Cache-Control, a digest field and Content-Type read | 4096, a path's | `http.header_line_bytes`, 8 KiB by default, never past Dagda's tree key bound: past it 414 for the target, 400 for a field | nginx `large_client_header_buffers`: one line in 8 KiB by default, the operator's to set |
| The tenants loaded | 1000 records | `tenants.bytes`, 256 MiB, at least one record | none: a protection, set by the operator |
| An upload's length | `Content-Length` only (411 otherwise) | also sent in chunks (RFC 9112 7.1), up to the tenant's upload max and one extent | nginx takes chunked request bodies, bounded by `client_max_body_size` |

The line bound applies only where Aonbharr stores or keys what it reads; other
fields are bound by Dannan's head alone, as accepting more than nginx is no
gap. It cannot pass Dagda's tree key bound, since a target's path is a key:
the start is refused, naming both, until Dagda lifts it.

A body sent in chunks is admitted to the spool for the most it may be, its
length unknown until its last chunk; finished, it keeps only what it holds and
gives the rest back. Past the most it is refused 413 once that much has come.

