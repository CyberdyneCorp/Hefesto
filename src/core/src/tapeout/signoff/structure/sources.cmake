# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/signoff/structure (the sign-off structural pass: element
# events, GDS and OASIS scanners, structure table, structural items),
# included by src/core/src/tapeout/signoff/sources.cmake.
# Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/die_area.cpp
  ${CMAKE_CURRENT_LIST_DIR}/evaluators.cpp
  ${CMAKE_CURRENT_LIST_DIR}/geometry.cpp
  ${CMAKE_CURRENT_LIST_DIR}/items_geometry.cpp
  ${CMAKE_CURRENT_LIST_DIR}/items_names.cpp
  ${CMAKE_CURRENT_LIST_DIR}/items_support.cpp
  ${CMAKE_CURRENT_LIST_DIR}/items_top.cpp
  ${CMAKE_CURRENT_LIST_DIR}/messages.cpp
  ${CMAKE_CURRENT_LIST_DIR}/record_cursor.cpp
  ${CMAKE_CURRENT_LIST_DIR}/scan_gds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/scan_oasis.cpp
  ${CMAKE_CURRENT_LIST_DIR}/table.cpp)
