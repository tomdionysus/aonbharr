#!/bin/sh
#
# Aonbharr - The File Server and Edge
#
# Copyright (C) 2026 Tom Cully <mail@tomcully.com>
# Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
#
# One CI step on Debian 13, as the nodes have it, in GitHub's runner, a local
# container or a build node; .github/workflows/ci.yml runs each as its own job.
#
#   tools/ci.sh stack      installs Dannan and Dagda, libraries and -dev packages, at the pins in
#                          CMakeLists.txt from the stack's apt repository (Debian 13, as root)
#   tools/ci.sh check      the header block on every source, and clang-format
#   tools/ci.sh release    g++ release build, warnings as errors, the stack's Boost
#                          only (pinned-boost), and the tests
#   tools/ci.sh clang      the same with clang++ (and -Wthread-safety)
#   tools/ci.sh asan       AddressSanitizer and UndefinedBehaviorSanitizer
#   tools/ci.sh tsan       ThreadSanitizer
#   tools/ci.sh coverage   a coverage build's tests; lcov report build-ci/coverage.info
#   tools/ci.sh dashboard  the dashboard on Node 24: tsc, vitest in Node and Chromium, the build
#
# Aonbharr exports no library, so there is no package step.
#
# Builds go under build-ci/ (AONBHARR_CI_OUT to move it), one job per CPU
# (AONBHARR_CI_JOBS to set it: no more than the cores claimed on a shared build
# node). Dannan and Dagda are linked as installed, never built from their sources
# into Aonbharr (the maintainer, 2026-12-07): the packages the stack step installs.
# An installed library carries no sanitizer, so until sanitized packages exist the
# asan and tsan steps alone build each pinned tag under the step's sanitizer and
# install it into build-ci/<step>-stack, which Aonbharr then finds; the tags are
# cloned from AONBHARR_DANNAN_REPOSITORY and AONBHARR_DAGDA_REPOSITORY, by default
# the public repositories.
# Needs g++ cmake ninja-build libssl-dev zlib1g-dev libyaml-cpp-dev libgtest-dev
# openssl, the stack step's packages, and for its step clang, clang-format or lcov.
# The dashboard step needs Node 24 and npm, and Chromium's libraries (playwright
# install-deps chromium, as root); its node_modules and Chromium are npm's and
# Playwright's own.

set -eu

top=$(cd "$(dirname "$0")/.." && pwd)
out=${AONBHARR_CI_OUT:-$top/build-ci}
jobs=${AONBHARR_CI_JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}
step=${1:-}
# The dashboard's Node: the build nodes' major, and package.json's @types/node line.
dashboard_node=24
dannan_version=$(sed -n 's/^set(AONBHARR_DANNAN_VERSION "\(.*\)")$/\1/p' "$top/CMakeLists.txt")
dagda_version=$(sed -n 's/^set(AONBHARR_DAGDA_VERSION "\(.*\)")$/\1/p' "$top/CMakeLists.txt")

# Dannan and Dagda at their pinned tags, under one sanitizer (address or thread), installed into
# build-ci/<dir>-stack. Built without their tests or tools; both install their test fixtures.
sanitized_stack() {
  dir="$1"
  sanitizer="$2"
  prefix="$out/$dir-stack"
  rm -rf "$out/$dir-src" "$prefix"
  mkdir -p "$out/$dir-src"
  git clone --quiet --depth 1 --branch "$dannan_version" "${AONBHARR_DANNAN_REPOSITORY:-https://github.com/tomdionysus/dannan.git}" "$out/$dir-src/dannan"
  git clone --quiet --depth 1 --branch "$dagda_version" "${AONBHARR_DAGDA_REPOSITORY:-https://github.com/tomdionysus/dagda.git}" "$out/$dir-src/dagda"
  cmake -S "$out/$dir-src/dannan" -B "$out/$dir-src/dannan-build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DDANNAN_BUILD_TESTING=OFF -DDANNAN_BUILD_TOOLS=OFF -DDANNAN_SANITIZE="$sanitizer" -DCMAKE_INSTALL_PREFIX="$prefix"
  cmake --build "$out/$dir-src/dannan-build" -j "$jobs"
  cmake --install "$out/$dir-src/dannan-build"
  cmake -S "$out/$dir-src/dagda" -B "$out/$dir-src/dagda-build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DDAGDA_BUILD_TESTING=OFF -DDANNAN_SANITIZE="$sanitizer" -DCMAKE_PREFIX_PATH="$prefix" -DCMAKE_INSTALL_PREFIX="$prefix"
  cmake --build "$out/$dir-src/dagda-build" -j "$jobs"
  cmake --install "$out/$dir-src/dagda-build"
}

# Warnings are errors in every build but the sanitizers': instrumented, g++
# warns inside libstdc++ and Asio, not in Aonbharr. The release and clang
# steps hold the warning gate.
configure() {
  dir="$1"
  shift
  cmake -S "$top" -B "$out/$dir" -G Ninja -DAONBHARR_BUILD_TESTING=ON -DAONBHARR_WARNINGS_AS_ERRORS=ON "$@"
  cmake --build "$out/$dir" -j "$jobs"
}

# Fails unless the sanitized libdannan and libdagda the build links call the
# runtime: a gate that links an uninstrumented library checks only Aonbharr.
instrumented() {
  for name in libdannan libdagda; do
    library=$(find "$out/$1-stack" -name "$name.so.*" -type f | head -n 1)
    [ -n "$library" ] || { echo "no $name.so under $out/$1-stack" >&2; exit 1; }
    count=$(nm -D --undefined-only "$library" | grep -c "$2" || true)
    echo "$library: $count $2 symbols"
    [ "$count" -gt 0 ]
  done
}

# Fails if aonbharrd, or the libdannan and libdagda it loads, was compiled
# against any Boost but the stack's: Boost comes only through dannan::dannan, at
# Dannan's exact pin, and Debian's own copy under /usr/include must never be
# compiled in.
pinned_boost() {
  libraries=$(ldd "$out/$1/aonbharrd" | awk '/lib(dannan|dagda)\.so/ {print $3}')
  [ -n "$libraries" ] || { echo "aonbharrd loads no libdannan or libdagda" >&2; exit 1; }
  for file in "$out/$1/aonbharrd" $libraries; do
    count=$(strings -a "$file" | grep -c '/usr/include/boost/' || true)
    echo "$file: $count paths under /usr/include/boost"
    [ "$count" -eq 0 ]
  done
}

case "$step" in
  stack)
    # The stack's apt repository, then the pinned packages; libdannan-dev brings the stack's Boost.
    apt-get install -y --no-install-recommends curl ca-certificates
    curl -fsSLo /etc/apt/sources.list.d/tomcully.sources https://tomcully.com/apt/tomcully.sources
    apt-get update
    # A -dev package needs exactly its own library, and apt alone would choose the newest patch: each
    # library is named too. Dannan's carries its minor in its name, Dagda's its whole version.
    apt-get install -y --no-install-recommends "libdannan${dannan_version%.*}=$dannan_version" "libdannan-dev=$dannan_version" \
      "libdagda$dagda_version=$dagda_version" "libdagda-dev=$dagda_version"
    ;;
  pinned-boost)
    pinned_boost "${2:?the build directory under build-ci/}"
    ;;
  check)
    cd "$top"
    # Listed once, into a variable, so that a git that cannot read the tree fails the step: in a
    # loop's words or a pipe it would leave nothing to check, and the step would pass.
    sources=$(git ls-files '*.h' '*.cpp' '*.h.in')
    [ -n "$sources" ] || { echo "no sources listed under $top" >&2; exit 1; }
    missing=0
    for f in $sources; do
      if ! head -3 "$f" | grep -qx '// Aonbharr - The File Server and Edge'; then
        echo "no header block: $f"
        missing=1
      fi
    done
    [ "$missing" = 0 ]
    formatted=$(git ls-files '*.h' '*.cpp')
    [ -n "$formatted" ] || { echo "nothing to format under $top" >&2; exit 1; }
    echo "$formatted" | xargs clang-format --dry-run -Werror
    echo "checked $(echo "$sources" | wc -l | tr -d ' ') sources"
    ;;
  release)
    configure release -DCMAKE_BUILD_TYPE=Release
    pinned_boost release
    "$out/release/aonbharr_tests"
    ;;
  clang)
    CXX=clang++ configure clang -DCMAKE_BUILD_TYPE=Release
    pinned_boost clang
    "$out/clang/aonbharr_tests"
    ;;
  asan)
    # DANNAN_SANITIZE instruments Aonbharr, Dannan and Dagda alike; the check
    # proves it before the suite runs.
    sanitized_stack asan address
    configure asan -DCMAKE_PREFIX_PATH="$out/asan-stack" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DAONBHARR_WARNINGS_AS_ERRORS=OFF -DDANNAN_SANITIZE=address
    instrumented asan __asan_
    ASAN_OPTIONS=detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1 "$out/asan/aonbharr_tests"
    ;;
  tsan)
    sanitized_stack tsan thread
    configure tsan -DCMAKE_PREFIX_PATH="$out/tsan-stack" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DAONBHARR_WARNINGS_AS_ERRORS=OFF -DDANNAN_SANITIZE=thread
    instrumented tsan __tsan_
    suppressions=$(cat "$out/tsan/tsan-suppressions.path")
    TSAN_OPTIONS="halt_on_error=1 second_deadlock_stack=1 suppressions=$suppressions" "$out/tsan/aonbharr_tests"
    ;;
  coverage)
    configure coverage -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS=--coverage -DCMAKE_EXE_LINKER_FLAGS=--coverage -DCMAKE_SHARED_LINKER_FLAGS=--coverage
    find "$out/coverage" -name '*.gcda' -delete
    (cd "$out/coverage" && ./aonbharr_tests)
    ignore=inconsistent,inconsistent,mismatch,negative,unused
    lcov --quiet --capture --directory "$out/coverage" --ignore-errors "$ignore" --output-file "$out/all.info"
    lcov --quiet --extract "$out/all.info" "$top/aonbharr/*" --ignore-errors "$ignore" --output-file "$out/library.info"
    lcov --quiet --remove "$out/library.info" "$top/aonbharr/test/*" --ignore-errors "$ignore" --output-file "$out/coverage.info"
    rm "$out/all.info" "$out/library.info"
    lcov --summary "$out/coverage.info" --ignore-errors "$ignore"
    ;;
  dashboard)
    # The Node the build nodes run, which @types/node follows: other Node is refused, not tried.
    node_major=$(node -p 'process.versions.node.split(".")[0]')
    [ "$node_major" = "$dashboard_node" ] || { echo "the dashboard is built on Node $dashboard_node, not $node_major" >&2; exit 1; }
    cd "$top/dashboard"
    npm ci --no-fund
    npx tsc
    npx playwright install chromium
    npm test
    npm run build
    ;;
  *)
    echo "usage: tools/ci.sh stack|check|release|clang|asan|tsan|coverage|dashboard|pinned-boost <dir>" >&2
    exit 2
    ;;
esac
