# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of the reliability area (openspec/changes/m10-reliability
# design D3): one executable hefesto_reliability_tests from every
# *_test.cpp under this directory, subdirectories included, so each
# workstream adds its tests as files in its own subdirectory (rules/,
# network/, solver/, cmd/, ...) without editing this file. Fixtures live in
# tests/data/reliability/ (HEFESTO_TEST_DATA_DIR).
#
# Owner: SCAFFOLD. Never edit for new tests.

file(GLOB_RECURSE _rel_test_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp")
list(SORT _rel_test_sources)
if(_rel_test_sources)
  hefesto_add_unit_test(hefesto_reliability_tests SOURCES ${_rel_test_sources} LIBS hefesto::core)
  target_compile_definitions(hefesto_reliability_tests PRIVATE
    HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
    HEFESTO_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data/reliability")
  target_include_directories(hefesto_reliability_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/tests/unit/common"
    # Private headers (reliability/em/parallel.hpp), as the plot and pcell tests do.
    "${PROJECT_SOURCE_DIR}/src/core/src")
endif()
