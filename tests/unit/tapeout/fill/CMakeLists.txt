# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of tapeout/fill (capability tapeout-fill-and-density;
# openspec/changes/m13-tapeout-fill/design.md D3). One executable,
# hefesto_tapeout_fill_tests, from every *_test.cpp in this directory and
# below (recursive glob), so each workstream adds test files (for example
# density/coverage_test.cpp) without editing this file. Fixtures:
# tests/data/tapeout/fill (HEFESTO_TEST_DATA_DIR).
# Owner: SCAFFOLD (this file); each test file is owned by the workstream of
# the module it tests.

file(GLOB_RECURSE _fill_tests CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp")
if(_fill_tests)
  hefesto_add_unit_test(hefesto_tapeout_fill_tests SOURCES ${_fill_tests} LIBS hefesto::core)
  target_compile_definitions(hefesto_tapeout_fill_tests PRIVATE
    HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
    HEFESTO_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data/tapeout/fill")
  target_include_directories(hefesto_tapeout_fill_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit/common")
  # The report tests parse the hefesto.density/1 JSON they check.
  target_link_libraries(hefesto_tapeout_fill_tests PRIVATE nlohmann_json::nlohmann_json)
endif()
