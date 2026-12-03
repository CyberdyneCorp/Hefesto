# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of tapeout/fill (capability tapeout-fill-and-density;
# openspec/changes/m13-tapeout-fill/design.md D3). One executable,
# hefesto_tapeout_fill_tests, from every *_test.cpp in this directory and
# below (recursive glob), so each workstream adds its test files (recipe/
# RECIPE, density/ COVERAGE and RULES, cmd/ COMMANDS, ...) without editing
# this file. HEFESTO_TEST_DATA_DIR is this directory.
# Owner: SCAFFOLD (this file); each test file is owned by the workstream of
# the module it tests.

file(GLOB_RECURSE _fill_tests CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp")

# The [m13-tapeout-fill-scaffold] header check: one translation unit per
# public header that includes only that header.
file(GLOB_RECURSE _fill_headers CONFIGURE_DEPENDS
     "${PROJECT_SOURCE_DIR}/src/core/include/hefesto/tapeout/fill/*.hpp")
set(_alone_sources)
foreach(_header IN LISTS _fill_headers)
  file(RELATIVE_PATH _rel "${PROJECT_SOURCE_DIR}/src/core/include" "${_header}")
  string(MAKE_C_IDENTIFIER "${_rel}" _id)
  set(_tu "${CMAKE_CURRENT_BINARY_DIR}/alone/${_id}.cpp")
  file(GENERATE OUTPUT "${_tu}" CONTENT
"// Generated: ${_rel} compiles on its own.
#include \"${_rel}\"
#include <string>
#include <vector>
std::vector<std::string>& fill_headers_compiled_alone();
namespace {
[[maybe_unused]] const bool kRegistered = (fill_headers_compiled_alone().push_back(\"${_rel}\"), true);
}
")
  list(APPEND _alone_sources "${_tu}")
endforeach()

hefesto_add_unit_test(hefesto_tapeout_fill_tests SOURCES ${_fill_tests} ${_alone_sources}
                      LIBS hefesto::core)
target_compile_definitions(hefesto_tapeout_fill_tests PRIVATE
  HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  HEFESTO_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(hefesto_tapeout_fill_tests PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/unit/common" "${CMAKE_CURRENT_SOURCE_DIR}")
