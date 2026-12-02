# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of tapeout/shuttle/scaffold. Owner: SCAFFOLD
# (openspec/changes/m13-tapeout-shuttle/design.md D3). Every *_test.cpp here
# is compiled into hefesto_tapeout_shuttle_scaffold_tests; extra libraries or
# definitions go below.

hefesto_add_area_tests(tapeout_shuttle_scaffold DATA_DIR tapeout/shuttle/scaffold)

# [m13-shuttle-scaffold] (tasks.md 2.2): every header under
# hefesto/tapeout/shuttle/ compiles alone. One generated translation unit per
# header includes it twice (self-contained and include-guarded); the test
# checks the count.
file(GLOB_RECURSE _shuttle_headers CONFIGURE_DEPENDS
     RELATIVE "${PROJECT_SOURCE_DIR}/src/core/include"
     "${PROJECT_SOURCE_DIR}/src/core/include/hefesto/tapeout/shuttle/*.hpp")
list(SORT _shuttle_headers)
set(_shuttle_header_tus)
foreach(_header IN LISTS _shuttle_headers)
  string(MAKE_C_IDENTIFIER "${_header}" _id)
  set(_tu "${CMAKE_CURRENT_BINARY_DIR}/header_alone/${_id}.cpp")
  file(CONFIGURE OUTPUT "${_tu}" CONTENT "#include \"${_header}\"\n#include \"${_header}\"\n")
  list(APPEND _shuttle_header_tus "${_tu}")
endforeach()
list(LENGTH _shuttle_headers _shuttle_header_count)
target_sources(hefesto_tapeout_shuttle_scaffold_tests PRIVATE ${_shuttle_header_tus})
target_compile_definitions(hefesto_tapeout_shuttle_scaffold_tests PRIVATE
  HEFESTO_SHUTTLE_HEADER_COUNT=${_shuttle_header_count})
