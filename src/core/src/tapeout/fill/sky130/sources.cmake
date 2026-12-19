# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/fill/sky130 (sky130 tiled fill),
# included by src/core/src/tapeout/fill/sources.cmake.
# Owner: SKYFILL (openspec/changes/m13-tapeout-fill/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/export.cpp
  ${CMAKE_CURRENT_LIST_DIR}/grid.cpp
  ${CMAKE_CURRENT_LIST_DIR}/session.cpp
  ${CMAKE_CURRENT_LIST_DIR}/stream_edit.cpp
  ${CMAKE_CURRENT_LIST_DIR}/tile_store.cpp
  ${CMAKE_CURRENT_LIST_DIR}/tiled.cpp)
