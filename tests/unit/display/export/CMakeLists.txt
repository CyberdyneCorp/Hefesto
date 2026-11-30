# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of display/export (view export to SVG and PNG). Owner: EXPORT
# (openspec/changes/m10-plot-route/design.md D3, D10). Every *_test.cpp here
# is compiled into hefesto_display_export_tests.

hefesto_add_area_tests(display_export DATA_DIR display/export)

if(TARGET hefesto_display_export_tests)
  # The tests decode the PNG they write (inflate, CRC) with the zlib already in the build.
  target_link_libraries(hefesto_display_export_tests PRIVATE hefesto::zlib)
  set(_svg_dir "${CMAKE_CURRENT_BINARY_DIR}/svg")
  target_compile_definitions(hefesto_display_export_tests PRIVATE HEFESTO_EXPORT_SVG_DIR="${_svg_dir}")

  # [cap:hefesto-rendering][req:View export to SVG and PNG]: every SVG the tests
  # write is well formed (Python's xml.etree; no C++ XML dependency, design D2).
  find_package(Python3 3.11 COMPONENTS Interpreter QUIET)
  if(Python3_FOUND)
    add_test(NAME "hefesto-rendering: exported SVG documents are well formed"
             COMMAND Python3::Interpreter -I "${CMAKE_CURRENT_SOURCE_DIR}/check_svg.py"
                     "$<TARGET_FILE:hefesto_display_export_tests>" "${CMAKE_CURRENT_BINARY_DIR}/svg_check")
    set_tests_properties("hefesto-rendering: exported SVG documents are well formed"
                         PROPERTIES LABELS "unit;display")
  endif()
endif()
