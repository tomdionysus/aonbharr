#
# Aonbharr - The File Server and Edge
#
# Copyright (C) 2026 Tom Cully <mail@tomcully.com>
# Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
#

cmake_minimum_required(VERSION 3.24)

# The tag, this number and `aonbharrd --version` are the same.
project(aonbharr VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Executables at the top of the build tree: ./build/aonbharr_tests, ./build/aonbharrd.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(AONBHARR_BUILD_TESTING "Build aonbharr_tests (GoogleTest)" OFF)
option(AONBHARR_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(AONBHARR_BUILD_FUZZING "Build each fuzz target as its own binary (libFuzzer, with clang)" OFF)
# Every parser of untrusted bytes, aonbharr/fuzz/<format>_fuzz.cpp: smoked by aonbharr_tests, and
# a libFuzzer binary each with AONBHARR_BUILD_FUZZING.
set(AONBHARR_FUZZ_TARGETS entry host path tenant)
# On: Dannan and Dagda are the installed packages (find_package), never copies, as a Debian build
# has it. Off: each is fetched at its pin.
option(AONBHARR_SYSTEM_DEPENDENCIES "Build against the installed Dannan and Dagda" OFF)

# Boost comes only through dannan::dannan, at Dannan's exact pin: a Boost found here first would
# define Boost::headers from another copy, and Dannan's own lookup would reuse it.
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto SSL)
find_package(Threads REQUIRED)
include(GNUInstallDirs)

# Dannan's one sanitizer switch, honoured by name for Aonbharr's own targets: `address` (ASan with
# UBSan) or `thread` (TSan). A sanitizer instruments every library in the process, so it builds
# Dannan and Dagda from source with the same flags; an installed library has none.
set(DANNAN_SANITIZE "" CACHE STRING "Sanitizer for every target: empty, address or thread")
if(DANNAN_SANITIZE STREQUAL "address")
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=address,undefined)
elseif(DANNAN_SANITIZE STREQUAL "thread")
  add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
  add_link_options(-fsanitize=thread)
elseif(NOT DANNAN_SANITIZE STREQUAL "")
  message(FATAL_ERROR "DANNAN_SANITIZE is address, thread or empty, not '${DANNAN_SANITIZE}'")
endif()
if(AONBHARR_SYSTEM_DEPENDENCIES AND NOT DANNAN_SANITIZE STREQUAL "")
  message(FATAL_ERROR "DANNAN_SANITIZE=${DANNAN_SANITIZE} needs Dannan and Dagda built from source: turn AONBHARR_SYSTEM_DEPENDENCIES off")
endif()

# Dannan, the network layer, and Dagda, the store, each at its tag, cloned from the sibling checkout
# into the build tree, so building Aonbharr never touches ../dannan or ../dagda. A path or a URL:
# STRING, as a PATH entry would make a URL given with -D into a path under the source tree.
set(AONBHARR_DANNAN_REPOSITORY "${CMAKE_CURRENT_SOURCE_DIR}/../dannan" CACHE STRING "Dannan's repository, a path or a URL")
set(AONBHARR_DAGDA_REPOSITORY "${CMAKE_CURRENT_SOURCE_DIR}/../dagda" CACHE STRING "Dagda's repository, a path or a URL")
# Not cache variables: a moved pin must take effect in a build tree that already exists. Pins move
# only at a minor release of theirs, or for a fix Aonbharr needs.
set(AONBHARR_DANNAN_TAG "0.14.1")
set(AONBHARR_DANNAN_VERSION "0.14.1")
set(AONBHARR_DAGDA_TAG "0.7.1")
set(AONBHARR_DAGDA_VERSION "0.7.1")
include(FetchContent)
if(AONBHARR_SYSTEM_DEPENDENCIES)
  # Dannan is found by minor, at least the pinned patch (its SameMinorVersion). Dagda's package
  # matches its release exactly: no release promises another's ABI yet.
  find_package(dannan ${AONBHARR_DANNAN_VERSION} CONFIG REQUIRED)
  find_package(dagda ${AONBHARR_DAGDA_VERSION} EXACT CONFIG REQUIRED)
else()
  # One process, one Dannan: a build that already has it keeps its own.
  if(NOT TARGET dannan::dannan)
    # OVERRIDE_FIND_PACKAGE: Dagda's find_package(dannan) takes this one, not an installed one.
    FetchContent_Declare(dannan GIT_REPOSITORY "${AONBHARR_DANNAN_REPOSITORY}" GIT_TAG "${AONBHARR_DANNAN_TAG}" OVERRIDE_FIND_PACKAGE)
    set(DANNAN_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(DANNAN_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(dannan)
  endif()
  if(NOT TARGET dagda::dagda)
    FetchContent_Declare(dagda GIT_REPOSITORY "${AONBHARR_DAGDA_REPOSITORY}" GIT_TAG "${AONBHARR_DAGDA_TAG}")
    set(DAGDA_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(dagda)
  endif()
endif()

# Every TSan run passes the stack's one list of suppressions, which Dannan names whether found
# installed or fetched; tools/ci.sh reads its path here.
if(DEFINED DANNAN_TSAN_SUPPRESSIONS)
  file(WRITE "${PROJECT_BINARY_DIR}/tsan-suppressions.path" "${DANNAN_TSAN_SUPPRESSIONS}")
endif()

# Only Aonbharr's own code is instrumented for libFuzzer's coverage, so the fuzzer explores
# Aonbharr's parsers and not Dannan's or Dagda's internals.
if(AONBHARR_BUILD_FUZZING)
  add_compile_options(-fsanitize=fuzzer-no-link)
endif()

add_library(aonbharr_warnings INTERFACE)
target_compile_options(aonbharr_warnings INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  # The lock annotations are checked, not decorative.
  target_compile_options(aonbharr_warnings INTERFACE -Wthread-safety)
endif()
if(AONBHARR_WARNINGS_AS_ERRORS)
  target_compile_options(aonbharr_warnings INTERFACE -Werror)
endif()

configure_file(aonbharr/include/aonbharr/version.h.in ${PROJECT_BINARY_DIR}/generated/aonbharr/version.h @ONLY)

add_subdirectory(aonbharr)
add_subdirectory(tools)

if(AONBHARR_BUILD_TESTING)
  find_package(GTest 1.14 CONFIG REQUIRED)
  add_subdirectory(aonbharr/test)
endif()
if(AONBHARR_BUILD_FUZZING)
  add_subdirectory(aonbharr/fuzz)
endif()
