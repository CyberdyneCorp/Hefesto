# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/fill (capability tapeout-fill-and-density), included by
# src/core/src/tapeout/sources.cmake. Backend-free core code: no GPU, UI or
# Raven header (scripts/check_core_includes.py).
# Owner: SCAFFOLD (openspec/changes/m13-tapeout-fill/design.md D3): this file
# lists the top-level files and includes one sources.cmake per module, only
# once it exists, each owned by its workstream:
#   recipe/    RECIPE
#   sky130/    SKYFILL
#   paint/     GFFILL
#   native/    NATIVE
#   obstruct/  FILLCELL
#   cell/      FILLCELL
#   density/   COVERAGE, RULES
#   report/    REPORT
#   cmd/       COMMANDS
# Add files to your module's sources.cmake; never edit this file.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/api.cpp
  ${CMAKE_CURRENT_LIST_DIR}/not_implemented.cpp)

foreach(_fill_mod IN ITEMS recipe sky130 paint native obstruct cell density report cmd)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_fill_mod}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_fill_mod}/sources.cmake")
  endif()
endforeach()
