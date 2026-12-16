# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/signoff/layers (the .lyp reader, grid table, layer item, export findings; .lyp, layer item, export findings),
# included by src/core/src/tapeout/signoff/sources.cmake.
# Owner: LAYERS (openspec/changes/m13-tapeout-signoff/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/layers.cpp
  ${CMAKE_CURRENT_LIST_DIR}/evaluator.cpp)
