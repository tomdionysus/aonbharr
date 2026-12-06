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
#   tools/ci.sh boost      installs the stack's Boost through Dannan's own boost step, run from
#                          Dannan's pinned tag, unless it is installed already
#   tools/ci.sh check      the header block on every source, and clang-format
#   tools/ci.sh release    g++ release build, warnings as errors, the stack's Boost
#                          only (pinned-boost), and the tests
#   tools/ci.sh clang      the same with clang++ (and -Wthread-safety)
#   tools/ci.sh asan       AddressSanitizer and UndefinedBehaviorSanitizer
#   tools/ci.sh tsan       ThreadSanitizer
#   tools/ci.sh coverage   a coverage build's tests; lcov report build-ci/coverage.info
#
# Aonbharr exports no library, so there is no package step.
#
# Builds go under build-ci/ (AONBHARR_CI_OUT to move it), one job per CPU
# (AONBHARR_CI_JOBS to set it: no more than the cores claimed on a shared build
# node). Dannan and Dagda are fetched at their pinned tags from the sibling
# checkouts when there are any, else from their public repositories
# (AONBHARR_DANNAN_REPOSITORY and AONBHARR_DAGDA_REPOSITORY to name others).
# Needs g++ cmake ninja-build dannan-boost1.92-dev libssl-dev zlib1g-dev
# libyaml-cpp-dev libgtest-dev openssl, and for its step clang, clang-format or lcov.

set -eu

top=$(cd "$(dirname "$0")/.." && pwd)
out=${AONBHARR_CI_OUT:-$top/build-ci}
jobs=${AONBHARR_CI_JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}
step=${1:-}
if [ -z "${AONBHARR_DANNAN_REPOSITORY:-}" ]; then
  if [ -d "$top/../dannan/.git" ]; then
    AONBHARR_DANNAN_REPOSITORY=$top/../dannan
  else
    AONBHARR_DANNAN_REPOSITORY=https://github.com/tomdionysus/dannan.git
  fi
fi
if [ -z "${AONBHARR_DAGDA_REPOSITORY:-}" ]; then
  if [ -d "$top/../dagda/.git" ]; then
    AONBHARR_DAGDA_REPOSITORY=$top/../dagda
  else
    AONBHARR_DAGDA_REPOSITORY=https://github.com/tomdionysus/dagda.git
  fi
fi

# Warnings are errors in every build but the sanitizers': instrumented, g++
# warns inside libstdc++ and Asio, not in Aonbharr. The release and clang
# steps hold the warning gate.
configure() {
  dir="$1"
  shift
  cmake -S "$top" -B "$out/$dir" -G Ninja -DAONBHARR_BUILD_TESTING=ON -DAONBHARR_WARNINGS_AS_ERRORS=ON \
    -DAONBHARR_DANNAN_REPOSITORY="$AONBHARR_DANNAN_REPOSITORY" -DAONBHARR_DAGDA_REPOSITORY="$AONBHARR_DAGDA_REPOSITORY" "$@"
  cmake --build "$out/$dir" -j "$jobs"
}

# Fails unless the sanitizer build's libdannan and libdagda call the runtime: a
# gate that links an uninstrumented library checks only Aonbharr.
instrumented() {
  for name in libdannan libdagda; do
    library=$(find "$out/$1" -name "$name.so.*" -type f | head -n 1)
    count=$(nm -D --undefined-only "$library" | grep -c "$2" || true)
    echo "$library: $count $2 symbols"
    [ "$count" -gt 0 ]
  done
}

# Fails if aonbharrd, libdannan or libdagda was compiled against any Boost
# but the stack's: Boost comes only through dannan::dannan, at Dannan's exact
# pin, and Debian's own copy under /usr/include must never be compiled in.
pinned_boost() {
  for file in "$out/$1/aonbharrd" $(find "$out/$1" -name 'libdannan.so.*' -type f) $(find "$out/$1" -name 'libdagda.so.*' -type f); do
    count=$(strings -a "$file" | grep -c '/usr/include/boost/' || true)
    echo "$file: $count paths under /usr/include/boost"
    [ "$count" -eq 0 ]
  done
}

case "$step" in
  boost)
    # Dannan's step, at the tag Aonbharr pins, installs the Boost that tag pins.
    tag=$(sed -n 's/^set(AONBHARR_DANNAN_TAG "\(.*\)")$/\1/p' "$top/CMakeLists.txt")
    rm -rf "$out/dannan-boost"
    mkdir -p "$out/dannan-boost"
    git clone --quiet --depth 1 --branch "$tag" "$AONBHARR_DANNAN_REPOSITORY" "$out/dannan-boost/src"
    DANNAN_CI_OUT="$out/dannan-boost/ci" "$out/dannan-boost/src/tools/ci.sh" boost
    ;;
  pinned-boost)
    pinned_boost "${2:?the build directory under build-ci/}"
    ;;
  check)
    cd "$top"
    missing=0
    for f in $(git ls-files '*.h' '*.cpp' '*.h.in'); do
      if ! head -3 "$f" | grep -qx '// Aonbharr - The File Server and Edge'; then
        echo "no header block: $f"
        missing=1
      fi
    done
    [ "$missing" = 0 ]
    git ls-files '*.h' '*.cpp' | xargs clang-format --dry-run -Werror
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
    configure asan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DAONBHARR_WARNINGS_AS_ERRORS=OFF -DDANNAN_SANITIZE=address
    instrumented asan __asan_
    ASAN_OPTIONS=detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1 "$out/asan/aonbharr_tests"
    ;;
  tsan)
    configure tsan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DAONBHARR_WARNINGS_AS_ERRORS=OFF -DDANNAN_SANITIZE=thread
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
  *)
    echo "usage: tools/ci.sh boost|check|release|clang|asan|tsan|coverage|pinned-boost <dir>" >&2
    exit 2
    ;;
esac
