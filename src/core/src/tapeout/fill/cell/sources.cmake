# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/fill/cell (the fill cell, digest and status),
# included by src/core/src/tapeout/fill/sources.cmake.
# Owner: FILLCELL (openspec/changes/m13-tapeout-fill/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/apply.cpp
  ${CMAKE_CURRENT_LIST_DIR}/drawn.cpp
  ${CMAKE_CURRENT_LIST_DIR}/fill_cell.cpp
  ${CMAKE_CURRENT_LIST_DIR}/written.cpp)
