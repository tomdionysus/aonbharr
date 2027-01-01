#
# Aonbharr - The File Server and Edge
#
# Copyright (C) 2026 Tom Cully <mail@tomcully.com>
# Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
#

# One binary, run directly: ./build/aonbharr_tests.
add_executable(aonbharr_tests
  fuzz_smoke_test.cpp
  names_claim_keeper_test.cpp
  names_claim_record_test.cpp
  names_claim_release_test.cpp
  names_entry_test.cpp
  names_namespace_test.cpp
  names_path_test.cpp
  names_paths_health_test.cpp
  names_route_test.cpp
  names_tenant_change_test.cpp
  names_tenant_claiming_test.cpp
  names_tenant_writes_test.cpp
  names_tenant_claims_test.cpp
  names_tenant_fields_test.cpp
  names_tenant_holding_test.cpp
  names_tenant_files_test.cpp
  names_tenant_intake_test.cpp
  names_tenant_loader_test.cpp
  names_tenant_order_test.cpp
  names_tenant_witness_test.cpp
  names_tenant_test.cpp
  node_admin_test.cpp
  node_held_administrators_test.cpp
  node_ioc_check_test.cpp
  node_issuers_test.cpp
  node_listeners_test.cpp
  node_settings_test.cpp
  node_stand_down_test.cpp
  node_administrators_test.cpp
  node_administrators_seed_test.cpp
  node_break_glass_test.cpp
  node_standing_test.cpp
  node_status_test.cpp
  node_versions_test.cpp
  rfc9110_tables_test.cpp
  serve_cache_control_test.cpp
  serve_digest_test.cpp
  serve_admin_api_test.cpp
  serve_drain_test.cpp
  serve_fairness_test.cpp
  serve_files_test.cpp
  serve_listing_query_test.cpp
  serve_media_type_test.cpp
  serve_new_tenant_test.cpp
  serve_spool_opener_test.cpp
  serve_spool_test.cpp
  serve_administrators_api_test.cpp
  serve_tenant_api_test.cpp
  serve_upload_key_test.cpp
  serve_uploads_test.cpp
  tools_aonbharrd_test.cpp
  version_test.cpp
)
# The fuzz targets, smoked by fuzz_smoke_test.cpp.
foreach(format ${AONBHARR_FUZZ_TARGETS})
  target_sources(aonbharr_tests PRIVATE ../fuzz/${format}_fuzz.cpp)
endforeach()
# OpenSSL by name only in the tests' certificate fixture (fixtures/tls_material.h), made as an
# operator's are; the daemon reaches crypto through Dannan's ports alone.
target_link_libraries(aonbharr_tests PRIVATE aonbharr dannan::testing dagda::test_fixtures lugh::client GTest::gtest_main OpenSSL::SSL OpenSSL::Crypto aonbharr_warnings)
# The process tests run the real daemon.
add_dependencies(aonbharr_tests aonbharrd)
target_compile_definitions(aonbharr_tests PRIVATE AONBHARRD_BINARY="$<TARGET_FILE:aonbharrd>"
  AONBHARR_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  # The example configuration the package installs, as configured (Linux alone).
  AONBHARR_EXAMPLE_CONFIG="${PROJECT_BINARY_DIR}/packaging/config.yaml"
  # Dannan's and Dagda's fixtures make their directories here, inside the build tree.
  DANNAN_TEST_TEMP_ROOT="${CMAKE_CURRENT_BINARY_DIR}/tmp")
