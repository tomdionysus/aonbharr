#
# Aonbharr - The File Server and Edge
#
# Copyright (C) 2026 Tom Cully <mail@tomcully.com>
# Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
#

# Public headers are aonbharr/include/aonbharr/*.h, included as "aonbharr/x.h"; everything else is
# included from the repository root as "aonbharr/<subsystem>/x.h".

# The server, linked into aonbharrd and the tests; static, as no other program links it.
add_library(aonbharr STATIC
  names/claim_record.cpp
  names/claim_release.cpp
  names/entry.cpp
  names/namespace.cpp
  names/path.cpp
  names/paths_health.cpp
  names/route.cpp
  names/tenant.cpp
  names/tenant_change.cpp
  names/claim_keeper.cpp
  names/tenant_claiming.cpp
  names/tenant_writes.cpp
  names/tenant_claims.cpp
  names/tenant_fields.cpp
  names/tenant_holding.cpp
  names/tenant_files.cpp
  names/tenant_intake.cpp
  names/tenant_loader.cpp
  names/tenant_order.cpp
  names/tenant_witness.cpp
  node/admin.cpp
  node/held_administrators.cpp
  node/issuers.cpp
  node/listeners.cpp
  node/settings.cpp
  node/stand_down.cpp
  node/administrators.cpp
  node/administrators_seed.cpp
  node/break_glass.cpp
  node/standing.cpp
  node/status.cpp
  node/versions.cpp
  serve/admin_api.cpp
  serve/cache_control.cpp
  serve/digest.cpp
  serve/drain.cpp
  serve/files.cpp
  serve/listing_query.cpp
  serve/media_type.cpp
  serve/new_tenant.cpp
  serve/request.cpp
  serve/spool.cpp
  serve/spool_opener.cpp
  serve/object_reads.cpp
  serve/spread.cpp
  serve/administrators_api.cpp
  serve/tenant_api.cpp
  serve/tenant_json.cpp
  serve/upload_key.cpp
  serve/uploads.cpp
  version.cpp
)
target_include_directories(aonbharr
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/generated>
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>
)
target_link_libraries(aonbharr
  PUBLIC dannan::dannan dagda::dagda Threads::Threads
  PRIVATE aonbharr_warnings
)
