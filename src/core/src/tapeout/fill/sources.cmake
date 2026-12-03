# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/fill (capability tapeout-fill-and-density), included by
# src/core/src/tapeout/sources.cmake. Backend-free core code: no GPU, UI or
# Raven header (scripts/check_core_includes.py).
#
# codes.inc is not compiled here: src/core/src/tapeout/codes.cpp includes it.
#
# Owner: SCAFFOLD (openspec/changes/m13-tapeout-fill/design.md D3). This
# file lists the fill-level files and includes one sources.cmake per module,
# only once it exists. Each module is owned by its workstream:
#   recipe/    RECIPE
#   sky130/    SKYFILL
#   paint/     GFFILL
#   native/    NATIVE
#   obstruct/  FILLCELL
#   cell/      FILLCELL
#   density/   COVERAGE (tasks 6.1-6.2), RULES (6.3-6.5)
#   report/    REPORT
#   cmd/       COMMANDS
# Add files to your subdirectory's sources.cmake; never edit this file.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/not_implemented.cpp)

foreach(_fill_sub IN ITEMS recipe sky130 paint native obstruct cell density report cmd)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_fill_sub}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_fill_sub}/sources.cmake")
  endif()
endforeach()
