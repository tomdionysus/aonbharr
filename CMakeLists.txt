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
set(AONBHARR_FUZZ_TARGETS administrator authorization cache_control claim_record digest entry host listing media_type path tenant
  tenant_change tenant_fields tenant_holding tenant_order)

# Boost and OpenSSL come only through dannan::dannan, at Dannan's pins: one found here first would
# define its targets from another copy, and Dannan's own lookup would reuse it.
find_package(Threads REQUIRED)
include(GNUInstallDirs)

# Dannan's one sanitizer switch, honoured by name for Aonbharr's own targets: `address` (ASan with
# UBSan) or `thread` (TSan). A sanitizer instruments every library in the process, so a sanitized
# build links Dannan and Dagda installed with the same flags (CMAKE_PREFIX_PATH).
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

# Dannan, the network layer, and Dagda, the store, are linked as installed, never built from their
# sources here: libdannan-dev and libdagda-dev from the stack's apt repository, or the prefix
# CMAKE_PREFIX_PATH names (a sanitized install, which tools/ci.sh builds for its sanitizer steps
# until sanitized packages exist). Pins move only at a minor release of theirs, or for a fix
# Aonbharr needs. Dannan is found by minor, at least the pinned patch (its SameMinorVersion);
# Dagda's package matches its release exactly, as no release promises another's ABI yet.
set(AONBHARR_DANNAN_VERSION "0.16.0")
set(AONBHARR_DAGDA_VERSION "0.8.6")
find_package(dannan ${AONBHARR_DANNAN_VERSION} CONFIG REQUIRED)
find_package(dagda ${AONBHARR_DAGDA_VERSION} EXACT CONFIG REQUIRED)
# Lugh's client, a static library: the check of an identity provider's tokens at the admin API.
find_package(lugh CONFIG REQUIRED)

# Every TSan run passes the stack's one list of suppressions, which Dannan's package names;
# tools/ci.sh reads its path here.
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

# The admin API's document, compiled in as it is in the tree: aonbharr/admin/openapi.json.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS aonbharr/admin/openapi.json)
file(READ aonbharr/admin/openapi.json AONBHARR_ADMIN_DOCUMENT)
configure_file(aonbharr/include/aonbharr/admin_document.h.in ${PROJECT_BINARY_DIR}/generated/aonbharr/admin_document.h @ONLY)

add_subdirectory(aonbharr)
add_subdirectory(tools)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  configure_file(packaging/aonbharr.service.in ${PROJECT_BINARY_DIR}/packaging/aonbharr.service @ONLY)
  configure_file(packaging/config.yaml.in ${PROJECT_BINARY_DIR}/packaging/config.yaml @ONLY)
  # systemd reads units and sysusers.d from <prefix>/lib, never a multiarch libdir.
  install(FILES ${PROJECT_BINARY_DIR}/packaging/aonbharr.service DESTINATION lib/systemd/system)
  install(FILES packaging/aonbharr.sysusers DESTINATION lib/sysusers.d RENAME aonbharr.conf)
  # An example, never /etc: an operator's configuration is not overwritten.
  install(FILES ${PROJECT_BINARY_DIR}/packaging/config.yaml DESTINATION ${CMAKE_INSTALL_DOCDIR}/examples)
endif()

if(AONBHARR_BUILD_TESTING)
  find_package(GTest 1.14 CONFIG REQUIRED)
  add_subdirectory(aonbharr/test)
endif()
if(AONBHARR_BUILD_FUZZING)
  add_subdirectory(aonbharr/fuzz)
endif()
