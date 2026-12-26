# Aonbharr - The File Server and Edge

[![CI](https://github.com/tomdionysus/aonbharr/actions/workflows/ci.yml/badge.svg)](https://github.com/tomdionysus/aonbharr/actions/workflows/ci.yml)
[![CodeQL](https://github.com/tomdionysus/aonbharr/actions/workflows/codeql.yml/badge.svg)](https://github.com/tomdionysus/aonbharr/actions/workflows/codeql.yml)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)

Aonbharr is a file server and CDN edge: a cluster of trusted machines that a
browser, `curl` and a download manager cannot tell from any other HTTP
server. Every member runs one daemon, `aonbharrd`, terminates TLS itself and
serves files over HTTP and HTTPS:

- as the origin, from files kept in the cluster, put there through an upload
  API;
- as an edge, from a persistent cache filled from the cluster, and later from
  origins outside it.

No member is special. It is built on
[Dannan](https://github.com/tomdionysus/dannan), the distributed system and
network layer, and [Dagda](https://github.com/tomdionysus/dagda), the store,
which holds the files, the namespace and Aonbharr's configuration alike.

## Status

**In development, with no release.** `aonbharrd` joins its cluster, opens its
store, and serves, takes and deletes whole files of up to 16 MiB over HTTPS.
Its listeners speak post-quantum TLS only, so `curl` with OpenSSL 3.5 can use
them and **a browser cannot yet**. Ranges, conditional requests and larger
files are not built. An upload refused early, such as one without its key, has
been seen as a 502 behind HAProxy instead of its 401, and a client that connects
directly may lose the answer, as the connection is closed while the body still
arrives. The upload is refused all the same. Progress is tracked in
[`TODO/ACTIVE.md`](TODO/ACTIVE.md);
the specification is [`TODO/2026-12-06-spec.md`](TODO/2026-12-06-spec.md).

## Building from source

On Linux (Debian trixie), with g++ or clang++, CMake, Ninja, OpenSSL, yaml-cpp,
GoogleTest, and Dannan and Dagda as installed packages at the versions
`CMakeLists.txt` pins (`AONBHARR_DANNAN_VERSION`, `AONBHARR_DAGDA_VERSION`),
from the Tir stack's apt repository. `libdannan-dev` brings the stack's Boost,
`dannan-boost1.92-dev`; Aonbharr takes Boost only through Dannan.

```sh
sudo curl -fsSLo /etc/apt/sources.list.d/tomcully.sources https://tomcully.com/apt/tomcully.sources
sudo apt update
sudo apt install g++ cmake ninja-build git libssl-dev zlib1g-dev libyaml-cpp-dev libgtest-dev \
  libdannan0.14=0.14.2 libdannan-dev=0.14.2 libdagda0.8.5=0.8.5 libdagda-dev=0.8.5
cmake -S . -B build -G Ninja -DAONBHARR_BUILD_TESTING=ON
cmake --build build
./build/aonbharr_tests
./build/aonbharrd --version
```

Dannan and Dagda are linked as installed, never built into Aonbharr;
`-DCMAKE_PREFIX_PATH` names another install, such as a sanitized one.
`tools/ci.sh <step>` runs each CI step, sanitizers included.

## Build options

| Option | Default | Meaning |
|---|---|---|
| `AONBHARR_BUILD_TESTING` | `OFF` | Build `aonbharr_tests` (GoogleTest) |
| `AONBHARR_WARNINGS_AS_ERRORS` | `OFF` | Treat compiler warnings as errors |
| `AONBHARR_BUILD_FUZZING` | `OFF` | Build each fuzz target as a libFuzzer binary, with clang |
| `DANNAN_SANITIZE` | empty | `address` (ASan with UBSan) or `thread` (TSan), for Aonbharr's targets; link Dannan and Dagda installed with the same sanitizer |

## Running a member

A member needs the cluster's key, a state directory, a directory for files'
bytes with a bound on it, and key custody: a passphrase or a systemd
credential that guards the node's own key. The cluster's key is a file every
member has alike. `/etc/aonbharr/config.yaml`:

```yaml
cluster:
  key: /etc/aonbharr/cluster.key
  state: /var/lib/aonbharr
  custody:
    passphrase_env: AONBHARR_PASSPHRASE
storage:
  data:
    path: /srv/aonbharr
    limit: 1000000000
https:
  tls:
    certificate: /etc/aonbharr/files.pem
    key: /etc/aonbharr/files.key
operations:
  tls:
    certificate: /etc/aonbharr/operations.pem
    key: /etc/aonbharr/operations.key
```

`storage.data.replicas` (default 3) is how many members keep each file's
bytes, all of them when there are fewer; give every member the same number. An
upload is acknowledged once a majority of those members have it on disk: at 3,
two; at 4, three. A member that can reach no other serves the files it keeps
and answers 503 for the rest, so with as many replicas as members each one can
serve every file alone. A new number is read when a member starts, and files
already stored are then brought up to it.

Files are served on port 443 (`https.listen.port`). `/health`, `/ready` and the API
under `/api/v1/` are on a listener of their own, 127.0.0.1 port 8443 unless
`operations.listen.address` and `operations.listen.port` say otherwise. Both
take TLS 1.3 with the group X25519MLKEM768 and an ML-DSA-65 certificate, and
nothing else; a member given a certificate of any other kind does not start.
A listener on a loopback address with no certificate serves plain HTTP, for a
TLS front on the same host: that is the relaxation `loopback.plain`, logged
WARN on each use and refused by `tls.relaxations.loopback.plain.refuse`. So
the operations listener, on 127.0.0.1 by default, needs a certificate only
when it is moved off loopback. The API asks for a bearer credential holding
`aonbharr:read`, or `aonbharr:admin`, which also changes things. Programs are
given theirs in `admin.tokens`, in the configuration file alone, which holds
each token's SHA3-256 and never the token (`dannan-admin token backup --scope
aonbharr:read` makes one, and prints the token once and its entry):

```yaml
admin:
  tokens:
    - subject: backup
      sha3_256: <64 hex digits>
      scopes: ["aonbharr:read"]
```

With none, and no issuer below, every API request that needs a credential is
answered 401.
`admin.issuers` lists the Lugh issuers whose access tokens are taken beside
these, each an `https://` URL exactly as its tokens name it, and
`admin.issuer_ca` the PEM file of roots their certificates chain to (default the
system's). A token is for the audience `aonbharr`. While an issuer's keys are not
read, its tokens are answered `503` and never `401`; the member starts without
them, and its files do not wait on them. An issuer's classical key exchange or
certificate is a named relaxation, logged on each use and refused by
`tls.relaxations.issuer.groups.refuse` or `tls.relaxations.issuer.peer.refuse`.

`admin.web` is the directory of the console module's build, served beside the
API and read when the member starts; `admin.origins` lists the origins whose
pages may call the API, none by default.
`admin.page_max` (default 1000) is the most items a page of
any list holds, and `admin.listing_visits` (default 100000) the most keys one
page of a tenant's paths visits. A tenant is added with `POST
/api/v1/tenants` and its settings changed whole with `PUT
/api/v1/tenants/{tenant}`, which needs the `ETag` from `GET` in `If-Match`;
either is answered once every member holds it, or 503 after
`admin.write_deadline` seconds (default 30), when `GET` says whether it was
made. Its body is at most `admin.body_bytes` (default 1 MiB). Any other
request may take `admin.deadline_ms` milliseconds (default 30000), and every
request's body and answer `admin.transfer_ms` more on the wire (default
30000), to be raised for slow clients. The cluster's key also gives the
store's key, so every member's file has to be the same. OpenSSL 3.5 makes a certificate:

```sh
openssl req -x509 -newkey mldsa65 -nodes -keyout files.key -out files.pem -days 90 \
  -subj /CN=www.example.org -addext subjectAltName=DNS:www.example.org
```

`SIGHUP` reads both certificates and `admin.tokens` again; one that cannot be used leaves the
old one in place, and is logged. The data directory has to exist. Make the node's custody once, then start it,
the passphrase in the variable named:

```sh
aonbharrd --init-custody
aonbharrd
```

`aonbharrd --help` lists every setting; one that is missing or cannot be used
stops the start, naming it.

### As a systemd service

`cmake --install` puts `aonbharr.service` under `lib/systemd/system`, its
system user under `lib/sysusers.d`, and an example `config.yaml` under the
documentation's `examples`. Nothing is written to `/etc`. The service runs as
the user `aonbharr`, keeps its state and files in `/var/lib/aonbharr`, and
takes its custody from a systemd credential, sealed once on each member after
the configuration and the cluster's key are in place:

```sh
systemd-sysusers
install -d -o aonbharr -g aonbharr -m 0700 /var/lib/aonbharr /var/lib/aonbharr/data
install -d -m 0700 /etc/credstore.encrypted
runuser -u aonbharr -- aonbharrd --cluster-state /var/lib/aonbharr \
  --init-custody --cluster-custody-credential aonbharr-custody \
  | systemd-creds encrypt --name=aonbharr-custody - /etc/credstore.encrypted/aonbharr-custody
systemctl enable --now aonbharr
```

`systemctl reload aonbharr` is the `SIGHUP` above. A data directory or spool
outside `/var/lib/aonbharr` needs a drop-in with `ReadWritePaths=`.

## Adding a tenant

A tenant is a set of host names and the files served under them. On any one
member, as the user the daemon runs as:

```sh
aonbharrd add-tenant --cluster-state <the node's state directory> --tenant-id example \
  --tenant-hosts www.example.org --tenant-entries-max 100000 --tenant-upload-max 1073741824
```

It prints the tenant's upload key to stdout, once: only a verifier of it is
kept. The running daemon writes the tenant to the cluster when it is sent
`SIGHUP`, and otherwise when it next starts. It needs every member of the
cluster to answer; until then the tenant waits, and the journal names the member
to bring back. The journal says that the tenant is added once every member holds
it. So no tenant is added or changed while a member is away; files are served
and uploads taken all the same.

A tenant's id is used once, and stays taken after the tenant is retired. Adding
an id that is taken changes nothing: the journal says so, and the waiting file
is yours to remove.

## Changing a tenant

A tenant's settings are changed by name. What is not named stays as it is, and
an empty value clears a setting, less the host names, the two bounds and
`tenant.durability`, which are never empty:

```sh
aonbharrd set-tenant --cluster-state <the node's state directory> --tenant-id example \
  --tenant-fallback /index.html --tenant-fallback-except /assets/ --tenant-fallback-except /.well-known/ \
  --tenant-cache no-cache --tenant-content-security-policy "default-src 'self'" \
  --tenant-x-content-type-options nosniff --tenant-headers 'X-Robots-Tag: noindex'
```

- `tenant.hosts` is every host name the tenant answers: name them all, as those
  not named are no longer served. `tenant.entries_max` and `tenant.upload_max`
  are its bounds; one set under what the tenant holds removes nothing.
- `tenant.index` is the file name that answers for a path ending in `/`:
  `index.html` for a new tenant, and empty for none.
- `tenant.fallback` is the file that answers for a path that has none, and
  `tenant.fallback_except` the path prefixes it leaves at 404.
- `tenant.cache` is the `Cache-Control` of the files uploaded without one.
- `tenant.durability` says when an upload is acknowledged. `replicated`, the
  default, is once a majority of the members that keep the file have it on
  disk, counting those that are away, so it survives the loss of any one of
  them. `durable` waits as well for every one of those members still counted as
  live: more copies at the answer, but uploads are answered 503 from the moment
  a member stops until the cluster counts it as gone. `persisted` is once one
  member has it on disk: an upload is not refused for want of more copies, and is
  lost with that disk if it fails before they have copied it. Its path is still
  committed by a majority of the members, so a member alone answers 503.
- The other settings are headers on every answer of the tenant's. The security
  headers a single-page app needs each have a setting named after the header;
  `aonbharrd --help` lists them. `tenant.headers` adds any other, one
  `Name: value` to an item, from the repeated `--tenant-headers` flag or a YAML
  list (quote each item); `Name:` alone takes a header away. It has no
  environment variable, since a value may hold a comma. The headers HTTP and
  Aonbharr answer for are refused (`Content-Type`, `Cache-Control`, `ETag`,
  `Location`, `Set-Cookie`, `Vary`, the framing headers, and any name starting
  `Proxy-`, `Access-Control-` or `Sec-`, among others), and so is a name given
  twice. Names are kept in lower case. A proxy in front must not set the same
  headers again, and its buffer for a response head must hold them.
  `Strict-Transport-Security` with `includeSubDomains` or `preload` binds every
  other site under the name, and browsers remember it.

`add-tenant` takes the same settings. The command leaves the change for the
daemon, which makes it when it is sent `SIGHUP`, and otherwise when it next
starts; the journal says what came of it. One change waits at a time: a second
is refused, naming the file that waits, and a change no longer wanted is taken
back by removing that file.

A change is made only when every member of the cluster answers and all hold the
same record; until then it waits, and the journal names the member to bring
back. The journal says that the tenant is changed once every member holds the
new record. If one stops in between, it says that the outcome is not known: the
change is kept, and settled when that member is back. A change that another has
written over meanwhile is not made again: the journal names the fields that
differ, and the file is yours to remove or leave anew.

Make one change at a time. Two made at once on two members are made one after
the other, but a member that stands still for more than ten minutes in the
middle of a change can undo one made meanwhile.

## A member that has gone

A machine that has died does not answer, so no tenant can be added or changed
until it is back. If it will not be back for a while, tell every live member
that it has gone:

```sh
aonbharrd stand-down --cluster-state <the node's state directory> --stand-down-member <its node id>
```

Run it as the daemon's user, on each live member, then send each daemon
`SIGHUP`. The member stays in the cluster without its vote, and tenants are
added and changed without it. Until every live member has been told, a change
is refused, and the journal names the members still to tell. A member heard
from recently is not stood down: one that is up leaves by draining. When the
machine comes back it votes again, and changes wait for it once more.

A member counts a new tenant's paths before it takes new ones for it. While the
tenant is written to steadily from elsewhere, that first count may not end;
pause the writes until its `aonbharr.paths` check is ready.

With that key, files are put, read and deleted at their own URLs:

```sh
curl --cacert files.pem -T report.pdf -H "Authorization: Bearer <the upload key>" https://www.example.org/docs/report.pdf
curl --cacert files.pem -O https://www.example.org/docs/report.pdf
```

## For other projects and agents

[`LLMS.yaml`](LLMS.yaml) is an index to this project for people, AI agents and
other software: what it is, its interfaces and standards, what it depends on
and where each document is.

## Contributing

See [`CONTRIBUTING.md`](CONTRIBUTING.md).

## Licence

GNU GPLv3; see [`LICENSE`](LICENSE).
