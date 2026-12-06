# Aonbharr - The File Server and Edge

[![CI](https://github.com/tomdionysus/aonbharr/actions/workflows/ci.yml/badge.svg)](https://github.com/tomdionysus/aonbharr/actions/workflows/ci.yml)
[![codecov](https://codecov.io/gh/tomdionysus/aonbharr/graph/badge.svg)](https://codecov.io/gh/tomdionysus/aonbharr)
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

**Aonbharr does not serve files yet.** `aonbharrd` starts as a node of a
Dannan cluster with its Dagda store open, reports itself not ready, and
serves nothing. Progress is tracked in [`TODO/ACTIVE.md`](TODO/ACTIVE.md);
the specification is [`TODO/2026-12-06-spec.md`](TODO/2026-12-06-spec.md).

## Building from source

On Linux (Debian trixie), with g++ or clang++, CMake, Ninja, OpenSSL, yaml-cpp,
GoogleTest and the stack's Boost, `dannan-boost1.92-dev` (Boost 1.92.0 exactly,
which Dannan finds; Aonbharr takes Boost only through Dannan):

```sh
sudo apt install g++ cmake ninja-build git dannan-boost1.92-dev libssl-dev zlib1g-dev libyaml-cpp-dev libgtest-dev
cmake -S . -B build -G Ninja -DAONBHARR_BUILD_TESTING=ON
cmake --build build
./build/aonbharr_tests
./build/aonbharrd --version
```

Dannan and Dagda are fetched at their pinned tags
(`-DAONBHARR_DANNAN_REPOSITORY` and `-DAONBHARR_DAGDA_REPOSITORY` name where
from); `-DAONBHARR_SYSTEM_DEPENDENCIES=ON` uses the installed packages
instead. `tools/ci.sh <step>` runs each CI step, sanitizers included.

## Build options

| Option | Default | Meaning |
|---|---|---|
| `AONBHARR_BUILD_TESTING` | `OFF` | Build `aonbharr_tests` (GoogleTest) |
| `AONBHARR_WARNINGS_AS_ERRORS` | `OFF` | Treat compiler warnings as errors |
| `AONBHARR_BUILD_FUZZING` | `OFF` | Build each fuzz target as a libFuzzer binary, with clang |
| `AONBHARR_SYSTEM_DEPENDENCIES` | `OFF` | Build against the installed Dannan and Dagda |
| `DANNAN_SANITIZE` | empty | `address` (ASan with UBSan) or `thread` (TSan), for every target, Dannan and Dagda included |

## Contributing

See [`CONTRIBUTING.md`](CONTRIBUTING.md).

## Licence

GNU GPLv3; see [`LICENSE`](LICENSE).
