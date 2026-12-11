# Contributing to Aonbharr

## Read first

`TODO/ACTIVE.md` is the plan and `TODO/COMPLETED.md` is the record. Aonbharr
is a file server and CDN edge, a hosted system on a stack with one set of
conventions: Dannan the network layer (`../dannan`) and Dagda the store
(`../dagda`), with Lugh (`../lugh`) as its identity provider and Manannan
(`../manannan`) answering DNS for it. Hosted systems use Dannan as their
network layer and Dagda for what they persist, and no code is duplicated
between the projects. The specification it is built from is
`TODO/2026-12-06-spec.md`.

`../dannan/CONTRIBUTING.md` is the reference text for the conventions the
projects share. This file follows it in everything but the project's name,
its "Read first", how it is built and tested, and what Dannan alone has.

Every change is checked against the stack's premise: no node is special;
Aonbharr replicates and persists nothing itself, which is Dagda's; membership
and placement are Dannan's; HTTP mechanics (ranges, conditionals, file-backed
bodies, SNI, the pooled client, compression, signed URLs) are Dannan's, and
large objects and ranged reads are Dagda's; nothing stands in for a primitive
that has not shipped; nothing acknowledges an upload before it is as durable
as it was asked to be. A change that cannot be made that way yet is not made
yet.

The four laws and five disciplines (`docs/principles-and-laws.md`, stated
for a file server, with the numbers every project in the stack cites them
by) govern every change here, cited by number. A change that touches
scheduling, admission, priority, retry or recovery says which law it serves
and which discipline it follows.

## Branches

- `main` is the last stable state. Nothing is committed to it directly; stable
  states reach it by merging `develop`.
- `develop` is where work happens.
- Work that needs isolation branches off `develop` as `feature/<short-name>` and
  merges back into `develop`.

## Tags and releases

- Tags are exactly `x.y.z` semver: annotated, no `v` prefix, no suffix, cut from
  `main`.
- The tag, the CMake `project(... VERSION ...)` and `aonbharrd --version` are
  the same number.
- A minor or patch release is tagged as soon as its full gate passes; a major
  release waits for the maintainer.
- Releases are built for arm64 only.

## Commits

- Subjects are short imperative prose, under 72 characters. No emoji, no ticket
  prefixes.
- Keep unrelated changes in separate commits: a move, a rename, a fix and a feature
  are four commits. A commit that moves files does not change their content.
- A commit message ends with its last line of prose. No tool attribution trailers.

## Building and testing

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DAONBHARR_BUILD_TESTING=ON \
  -DAONBHARR_WARNINGS_AS_ERRORS=ON
cmake --build build -j8
./build/aonbharr_tests
```

Dependencies are linked, never copied: Dannan and Dagda are the installed
packages at the versions pinned in `CMakeLists.txt` (`AONBHARR_DANNAN_VERSION`,
`AONBHARR_DAGDA_VERSION`), `libdannan-dev` and `libdagda-dev` from the stack's
apt repository, found by `find_package`; `-DCMAKE_PREFIX_PATH` names another
install. Nothing is fetched, vendored or built from a sibling's sources into
Aonbharr, and building never touches the sibling checkouts. `aonbharrd` refuses to start if a linked library is not the version
its headers were.

Run the test binary rather than `ctest`. `tools/ci.sh <step>` is one CI step
on Debian 13, as the nodes have it: `stack` (the pinned
Dannan and Dagda, each library named beside its `-dev` package, with the stack's Boost), `check` (the header block and the format),
`release`, `clang`, `asan`, `tsan` (both linking Dannan and Dagda built at
their pinned tags under the same `DANNAN_SANITIZE` and installed into
`build-ci/<step>-stack`, until sanitized packages exist) and `coverage`. Aonbharr exports no library, so
there is no `package` step. Hosted CI (`.github/workflows/ci.yml`) runs each
on a push to `main` or `develop` and on a pull request, never for a change to
markdown alone, every step on arm64 (releases are arm64 only); a newer push
cancels the run it supersedes. CodeQL analyses each push to `main` and once a
week.

The project's own sessions build and test on the shared build servers only,
never on the workstation: claim cores on the board, run `tools/ci.sh <step>`
with `AONBHARR_CI_JOBS` no more than the cores claimed, under `nice 19`, and
release the claim when the job ends. Before a push that changes code, `clang`
runs as well as `release`: g++ has no thread-safety analysis, and clang's
findings there are errors. Sanitizers run at a minor release's gate, or to hunt a bug that cannot be pinned any other way. What hosted CI
cannot reach (a cluster of real machines serving real browsers, `curl` and
download managers) is a gate run by hand.

Write tests from the specification, the RFCs (9110, 9111 and those they
cite) and the laws, not from the current behaviour. A test is never deleted.
Time is injected and stepped, never slept.

## Dependencies

Dannan, Dagda, Boost (Asio, through Dannan), OpenSSL 3 (through Dannan's
ports) and yaml-cpp (through Dannan's settings reader), plus GoogleTest for
the test build. Prefer writing something by hand over adding a library, and
say so if a dependency really is the right call; every added dependency is
recorded in the README's install line.

## Layout

One layout for all the projects, as `../dannan/CONTRIBUTING.md` "Layout"
gives it, with `<p>` = `aonbharr`: the library target `aonbharr` in
`aonbharr/`, public headers in `aonbharr/include/aonbharr/`, subsystems in
`aonbharr/<subsystem>/`, interfaces in `aonbharr/contract/`, tests in
`aonbharr/test/` (one binary `aonbharr_tests`, fixtures in
`aonbharr/test/fixtures/`), fuzz targets in `aonbharr/fuzz/`, tools in
`tools/` (`tools/aonbharrd.cpp` builds `aonbharrd` and is the composition
root). No presets.

## Shared code

What more than one project needs lives once, in the lowest project that
needs it, and the others link it. When Aonbharr finds itself writing
something another project has, or needs, it asks that project's session
instead, and waits.

## Errors

An operation that could not happen throws (`std::invalid_argument` for a
caller's mistake, `std::runtime_error` or a named subclass for bytes or a
system that refused). An operation that happened returns its result, and one
that happened on more than one node returns its evidence (who answered, what
failed and why), never a bare boolean. A read that finds nothing succeeds
with an empty value.

## Style

- Formatting is `.clang-format` (Google base, 160 columns): run `clang-format -i`
  on the files you changed. Two-space indent, `#pragma once`, braces on the same
  line, headers `.h`.
- `snake_case` for functions, methods, variables and files; `PascalCase` for
  types; private and protected members prefixed with `_`; constants
  `snake_case` `inline constexpr`. Namespaces are `aonbharr::<subsystem>`.
- Every source file starts with the Aonbharr header block (`tools/ci.sh check`
  checks it).
- No emoji anywhere.
- Inversion of control by plain code: every class receives its dependencies
  through its constructor; one composition root wires the concrete objects by
  hand; a port, with a real adapter and a fake, for everything outside the
  process. `node_ioc_check_test.cpp` fails if any of it is named elsewhere.
- All crypto goes through Dannan's ports; Aonbharr names no crypto library.
- Each component logs through its own scoped logger.
- Thread-safety annotations on every guarded member; contracts declare their waits
  and thread safety beside each operation.
- Comments are sparse and explain intent, not mechanics.

## Plan

`TODO/ACTIVE.md` is the plan and `TODO/COMPLETED.md` is the record. Move items
across as they land, with the gate counts.
