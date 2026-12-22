# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# The M9 security review (openspec/changes/m9-lvs-simulation task 18.1, design
# D22; docs/contributing/security.md). Owner: SECURITY.
#
#   hefesto_security_tests              hostile setup files, decks and raw files
#                                       (core only) and the entitlement check
#   hefesto_security_confinement_tests  hefesto-simd's confine() in a forked
#                                       child, and a hostile deck through the
#                                       worker with the stand-in adapter
#                                       (Linux, macOS)

hefesto_add_unit_test(hefesto_security_tests
  SOURCES m9_setup_hostile_test.cpp m9_deck_hostile_test.cpp m9_raw_hostile_test.cpp m9_entitlement_test.cpp
  LIBS hefesto::core)
target_compile_definitions(hefesto_security_tests PRIVATE HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(hefesto_security_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit/lvs/setup")

if(APPLE)
  set(_security_sandbox "${PROJECT_SOURCE_DIR}/src/simd/sandbox/sandbox_macos.cpp")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(_security_sandbox "${PROJECT_SOURCE_DIR}/src/simd/sandbox/sandbox_linux.cpp")
endif()
if(NOT _security_sandbox OR NOT TARGET hefesto_cli_lib OR NOT TARGET hefesto_fake_adapter)
  return()
endif()
hefesto_add_unit_test(hefesto_security_confinement_tests
  SOURCES m9_confinement_test.cpp m9_worker_confinement_test.cpp ${_security_sandbox}
  LIBS hefesto_cli_lib)
target_include_directories(hefesto_security_confinement_tests PRIVATE
  "${PROJECT_SOURCE_DIR}/src/simd" "${PROJECT_SOURCE_DIR}/tests/unit/platform")
add_dependencies(hefesto_security_confinement_tests hefesto-simd hefesto_fake_adapter)
target_compile_definitions(hefesto_security_confinement_tests PRIVATE
  HEFESTO_SIMD="$<TARGET_FILE:hefesto-simd>"
  HEFESTO_FAKE_ADAPTER="$<TARGET_FILE:hefesto_fake_adapter>")
