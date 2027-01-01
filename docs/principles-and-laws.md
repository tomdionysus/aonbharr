# Aonbharr principles and laws

These principles and laws govern every part of Aonbharr: `aonbharrd`, its
upload and administration API and the administration frontend. They define
the conceptual boundary of the product and the priority contract every
component must preserve. They are constraints on design and implementation,
not performance aspirations.

The four scheduling laws and five self-healing disciplines keep the numbers
and order every project in the Tir stack cites them by, so "law 2" or
"discipline 5" means the same thing in Aonbharr as in Dannan or Dagda. Each
change that touches scheduling, admission, priority, retry or recovery says
which law it serves and which discipline it follows.

## The principle behind the laws

Aonbharr is built for the people who use it and run it. A person
downloading a file, a program fetching an asset, a publisher uploading one,
and an operator administering the cluster come before Aonbharr's own work,
which is nonetheless never left undone: cache filling nobody asked for,
revalidation in the background, eviction, garbage collection and replication
catching up. An answer a client is given is never a guess about what the
cluster holds.

It is built to an elite standard of engineering practice. It recovers by
itself from a node lost, an upload cut off, an outside origin gone silent or
a split healed, without an operator's hand. It proves what it claims: correct
HTTP is shown by its RFC clauses tested and by real clients run against a
cluster, an upload is acknowledged only once it is as durable as it was asked
to be, and a purge that has returned is never undone by a node that missed
it. It is bounded in every resource and every wait: every parser of what a
client or an origin sends, every queue, cache and buffer, and every deadline.

For an upload that means a majority of the members chosen to keep the file,
those that are away counted, has its bytes on disk before the answer is a
success; short of that the answer is 503 and the upload is safe to make
again. The record of its path, and so a DELETE, is not yet held to the same:
a member cut off from its peers long enough to count none of them as active
commits a record alone.

The reserved shares of law 2 are Dannan's and Dagda's to give, as Aonbharr
schedules nothing itself, and the versions it is built on do not give them
in full: under steady client work their lower classes can still be left
waiting.

The laws and disciplines below are how that principle is kept.

## Conceptual principles

### Aonbharr is a file server

Aonbharr holds files and serves them over HTTP, and caches files held
elsewhere: the namespace of paths, the files' bytes, who may upload and
replace them, and how long a cached copy stays fresh. It is not an
application server, a media transcoder, a git server or a general-purpose
object database. A feature outside serving and caching files is added only by
the owner's decision, never because a neighbouring product has it.

### Authority and presentation remain separate

The cluster owns the truth: which path names which content, which bytes that
content is, who may change it, how durable each acknowledged upload is, and
which purge generation is current. The client owns presentation: what it
asks for, which range, which representation, whether it already holds a
valid copy.

**The server serves facts; the client negotiates.** The server states what a
path holds, its validators (the strong ETag from the content id, the time it
was last modified), its length and its freshness. Ranges, conditionals and
encodings are the client's to ask for, by HTTP's own negotiation. The server
answers what was asked and never claims a validator, a range or a freshness
it cannot keep.

The administration frontend's model mirrors the API. It must not infer
cluster truth, invent a parallel model, or treat a cached page as authority.

### Control, data and cache are distinct

Aonbharr separates control (membership, health, readiness, configuration,
the namespace and purge generations in Dagda's registers), immutable DATA
(file content in Dagda's objects, addressed by content id) and optional,
non-authoritative CACHE (cached content on an edge, cached responses from an
outside origin, decoded metadata). Every component preserves this
distinction in its own behaviour:

- control and status operations remain responsive independently of
  downloads, uploads, cache filling and eviction;
- DATA is read from Dagda's objects by the ids the namespace names;
- a cached copy is an optimisation, never proof of what a path holds now. It
  is served only while its key, which carries the purge generation, is
  current and HTTP's freshness rules allow it.

### A transfer has one owner

A download or an upload is one exchange, owned by the connection that
carries it. The exchange owns its reads and its spool; nothing else
creates, replaces or abandons them. When the client goes, the exchange ends
and releases what it held, within a deadline. An upload holds no claim on
its content: the write itself keeps the object from Dagda's collector for
longer than an upload may take to name it, and once its path names it, the
register holds it.

A miss that several readers wait on has one fill, owned by the cache, not by
any one reader: a reader that leaves does not cancel the fill others still
wait on, and the last reader leaving makes the fill speculative work.

### Work is bounded and event-driven

Demand, resource availability, completion, queue transitions and pressure
thresholds wake work through events. Polling, artificial quiet periods and
unbounded hidden work are not substitutes for explicit ownership and bounded
state transitions.

Retries, buffering, recovery, queues and caches must be bounded. Failure and
degraded states must be visible and actionable rather than becoming
indefinite waiting.

### Compatibility is explicit

Correct HTTP is defined by named gates: the clauses of RFC 9110 (semantics,
ranges, conditionals), RFC 9111 (caching) and RFC 9112 (HTTP/1.1) that
Aonbharr implements, each tested, and real clients (browsers, `curl`, a
download manager resuming) run against a cluster. Every feature Aonbharr
advertises (ranges, an encoding, a protocol in ALPN) is one it serves
completely. A relaxation for a client or an origin that cannot do the
post-quantum handshake is deliberate, named, logged and refusable, and must
not silently weaken a guarantee, an access check or the priority contract.

## The classes of work

- **Control** is health, membership, readiness, configuration, the namespace
  and purge-generation reads and writes needed to admit and answer a request,
  status, cancellation and shutdown. It must stay answerable whatever else is
  happening, because it is how the cluster, DNS steering, a load balancer and
  the operator find out anything at all.
- **A client** is a person or program using the system right now:
  downloading, uploading, or using the API and the frontend. A download is its
  request, its namespace lookup, its validators and its bytes as they stream
  out, including the cache fill the reader is waiting on. An upload is its
  bytes as they stream in, their checks, their being made as durable as asked,
  the namespace write and its answer. Downloads and uploads are equals: neither
  yields to the other because of what it is. A purge request is client work
  until it answers.
- **A loader** is durable work somebody asked for that must finish but need
  not finish first: a warm-up an operator asked for, the copies an upload owes
  past the durability it was acknowledged at, and pull-through fills of an
  outside origin's content once no reader waits on them.
- **Speculative** work is everything nobody is waiting for: revalidation of a
  fresh-enough copy in the background, prefetch, eviction, garbage collection
  of unclaimed content, compaction of logs and metrics, diagnostics. Nobody
  waits for it, but it must happen: none of it is switched off or starved
  because the node is busy (law 2). A cache past its bound, a stale copy not
  revalidated, content nothing names not collected, and logs and metrics not
  compacted are all owed progress; eviction above all, because a cache that
  cannot evict cannot admit a reader's fill (law 4, discipline 5).

Work has exactly one class, and every part of Aonbharr that admits, paces,
schedules or measures work reads that one class from Dannan's work classes.
None keeps its own notion of which work is which.

A request's class is the class of answering it; the work it starts has its
own. A download is client work from its first byte to its last, and the
background revalidation a stale-while-revalidate answer sets off is
speculative; a request to warm a path is answered as client work and run as
loader work.

What work may wait on is said beside its class: by default control may wait
on its own state and locks, never on file content, the network to an outside
origin or a slow client, and every other class on anything; work may allow
itself less, never more.

## Scheduling laws

1. **Thou Shalt Not Make Control Wait.** Cluster membership, health,
   readiness, configuration, cancellation, shutdown and the bounded control
   work needed to admit a client's request must never queue behind or execute
   inline with bulk data work. Control has independently reserved admission
   and execution capacity which lower classes never occupy. Shared physical
   capacity may be used work-conservingly only while an independent control
   submission credit and a bounded completion path remain available.
   Control's reservation is a floor, not a share of the clients': it is set
   aside first, and client priority operates within what remains. A node that
   streams files perfectly while failing to answer its health check has broken
   this law, and DNS steering and its peers will both take it for dead.
2. **Thou Shalt Not Make The Client Wait. And no client may be allowed to
   make another client wait.** Downloads and uploads, with the control work
   required to serve them, have priority over everything but control, to a
   point, and equal priority. Maintenance and background work must happen: a
   share of the node's CPU, bandwidth, memory and time is always reserved for
   it, an idle node gives it all of them, and its share rises as its backlog
   grows, up to a bound, whatever the clients are doing. The loader has a
   reserved share of its own. Within what is left clients come first, and
   loader and background work may cost a client no more than their shares. The
   shares are options with documented defaults, not part of the law; none of
   them may be zero.
   The second clause is not a footnote: protecting clients as a class against
   loader and speculative work is only half of the law. One client must not be
   able to consume a shared resource to the point where another cannot start:
   a slow reader holding buffers, a many-range request, one huge upload
   filling the spool, one hot object's fill starving the misses behind it.
   Every per-client resource needs a bound per account, a bound per address
   for clients with no account, and a component-wide one.
3. **Thou Shalt Not Make The Loader Wait, Unless It Would Make A Client
   Wait.** In the absence of client contention, warm-ups, owed copies and
   pull-through fills must use the available storage, network, CPU and
   replication capacity. They may be paced for hard capacity, durability,
   bounded memory, fairness or an outside origin's genuine limits, but not by
   an artificial quiet period or the mere existence of other loader work. Its
   second clause makes it subordinate to law 2: loader work yields to a client
   rather than negotiating with one, down to its reserved share and no
   further.
4. **Thou Shalt Not Shoot Thyself In The Foot.** No operation, code path or
   subsystem may leave a node, a namespace or the cluster in a state it cannot
   recover from on its own. It is different in kind from the three above: laws
   1-3 decide who goes first, this one decides what may not be done **at any
   priority**. It is a veto over all three and where it conflicts it wins,
   because a component that has destroyed itself serves no client.

   "Non-recoverable" is deliberately broad, and means any of these:

   - it needs physical access to fix, which on a remote node means an outage
     lasting until somebody travels;
   - it needs manual state surgery, or an operator who knows an undocumented
     incantation;
   - it loses data that was already acknowledged, an upload above all, or
     serves content a returned purge removed;
   - it cannot be stopped or restarted cleanly, so the ordinary remedy is
     unavailable;
   - it degrades without bound and offers no path back - a loop that will not
     finish, a queue that will not drain, a cache that cannot evict, a budget
     that cannot admit one item.

   The last is the easiest to ship by accident and the hardest to see, because
   the component stays up and reports itself healthy the whole time.

   Its test: *if this goes wrong on the node furthest away, does it come back
   without me?* If the honest answer is no, it does not ship in that form.

These laws define priority, not polling. Client demand, resource
availability, durability completion, queue transitions and pressure
thresholds must wake or pace work through events.

They also define priority, not exclusion. The strict order is:

```text
control > client >> loader > speculative
```

Capacity is work-conserving where safe, but a lower class may have only a
bounded amount of non-pre-emptible work outstanding when a higher class
arrives. The loader's share and the background share must each prove
continued progress under sustained downloading and uploading, for every kind
of work in the class: revalidation, prefetch, eviction, garbage collection,
compaction and diagnostics alike. A gate that waits for the node to be quiet
breaks this.

## Self-healing disciplines

Law 4 comes with five disciplines governing how a component behaves when
something is wrong. They exist because a system whose failures do not fail
loudly produces outages that are only visible one at a time, each hiding the
next. They are cited by number like the laws.

1. **Re-derive, don't assert.** A check that fails against recorded evidence
   probes the ground truth and re-stamps the evidence. It never retries the
   stale assertion, and bookkeeping that could be cheaply re-derived is never
   trusted over the truth it records. (A cache entry whose content id does not
   hash to its bytes is dropped and filled again, not served.)
2. **One work-item policy.** Every retried unit of work has backoff, a failure
   budget, a parked state that is visible, and an operator action. No loop
   retries at a fixed interval, and no wait on another component lacks a
   deadline. "Not yet" must never silently become "forever". (An outside
   origin that fails is backed off and parked visibly; stale-if-error serves
   meanwhile, within its bound.)
3. **Recover by resolving.** Recovery paths do not throw on an inconsistency
   that has a deterministic resolution: they resolve it, log one line, record
   the outcome so the next start does not see it again, and count it. Only a
   genuinely fatal condition may refuse to start: for recovery, that is key
   mismatch or header corruption. A configuration the node cannot work with is
   a separate matter, refused at startup for the operator to correct. A
   component that stays up with a counter to read beats one that exits
   correctly. (A spool left by an upload cut off at a crash is removed at
   start and counted.)
4. **Compact history out of the hot path.** The size of live state is a
   function of what is live, not of its history. Replaced versions, purge
   history and resolved conflicts belong in separately compacted structures,
   so that lookup, merge, replay and transfer cost scales with the namespace
   rather than with its past.
5. **A bound smaller than one unit of its own work is not a bound.** A cache
   whose eviction policy can evict everything a running operation needs to
   make progress converts a linear operation into a quadratic one, silently.
   The same holds for any budget: if it cannot admit one item, it does not
   degrade gracefully, it fails superlinearly and without a log line. Prefer a
   bound derived from the observed unit size over a byte count chosen when the
   unit was smaller, make a budget that cannot admit one item a visible error
   at startup, and count pinned or exempt entries against the budget rather
   than reporting a capacity the caller cannot actually use. (An edge cache
   holds at least one whole piece of the largest object being served; a file
   larger than the cache is streamed through it a piece at a time, never held
   whole.)

## Non-bypassable end-to-end invariant

Classification at the transport, API or frontend boundary is necessary but
insufficient. Priority must accompany a request through every resource it
can wait for or occupy:

```text
client intent -> transport (TLS, HTTP) -> server admission
              -> executor -> lock -> buffer/byte credit -> CPU work
              -> namespace lookup -> cache or Dagda read or write
              -> replication or origin fetch -> response stream
```

No function called from bounded work may hide an unbounded subordinate
operation. A lower-priority operation may not hold a shared lock, executor
slot, buffer reservation, network allowance, cache slot or object claim while
waiting for slow work if doing so can block control or client progress.

Priority inversion is a correctness failure, not merely a poor benchmark.
Warm-ups, background revalidation, eviction, garbage collection and
diagnostics must not delay a namespace lookup, a download in flight, an
upload in flight or its answer by more than their shares cost (law 2).

These are software scheduling invariants, not a promise that failed hardware,
an unavailable peer or a slow outside origin has zero latency. When a
required resource is unavailable, the higher class must complete from
already-published state where its contract permits (a stale copy within
stale-if-error) or fail or degrade within an explicit boundary. It must never
wait indefinitely while lower-priority work continues against the same
resource.

## Review gates

Any material change is reviewed against these questions, beside the gates in
`CONTRIBUTING.md`.

- Can control, cancellation, shutdown or error recovery become queued behind
  downloads, uploads, cache fills, eviction or speculative work? (Law 1.)
- Can a download or an upload wait for unrelated bookkeeping, warm-up,
  revalidation or another client's work? Does either yield to the other?
  Can one client's slow reading, many ranges or huge upload starve another?
  (Law 2.)
- Is a warm-up, owed copy or pull-through fill held back by anything other
  than a client or a genuine hard limit? (Law 3.)
- Can any loader or background work be switched off, given a zero share or
  starved because the node is busy? Does an idle node give background work
  everything, and does its share rise with its backlog? (Laws 2 and 4.)
- If this goes wrong where nobody can reach it, does it come back on its own?
  Can an acknowledged upload be lost, or purged content be served again?
  (Law 4.)
- Is any retry, queue, buffer, cache, spool, recovery loop or in-flight
  exchange unbounded, or bounded below one unit of its own work?
  (Disciplines 2 and 5.)
- Is polling being introduced where an event or owned state transition
  exists?
- Is a cached copy being mistaken for what a path holds, or for permission?
- Does a compatibility path or a TLS relaxation silently change a guarantee,
  an access check or the priority contract?

If any answer is uncertain, add characterization or regression coverage
before changing the mechanism.
