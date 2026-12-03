# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of route/maze (the maze engine (blockage, estimate, search, heaps, paths, paint conversion)),
# included by src/core/src/route/sources.cmake.
# Owner: MZ (openspec/changes/m10-plot-route/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/blockage.cpp
  ${CMAKE_CURRENT_LIST_DIR}/contacts.cpp
  ${CMAKE_CURRENT_LIST_DIR}/dest.cpp
  ${CMAKE_CURRENT_LIST_DIR}/enclosure.cpp
  ${CMAKE_CURRENT_LIST_DIR}/estimate.cpp
  ${CMAKE_CURRENT_LIST_DIR}/estimate_build.cpp
  ${CMAKE_CURRENT_LIST_DIR}/extend.cpp
  ${CMAKE_CURRENT_LIST_DIR}/heap.cpp
  ${CMAKE_CURRENT_LIST_DIR}/layout.cpp
  ${CMAKE_CURRENT_LIST_DIR}/paint_path.cpp
  ${CMAKE_CURRENT_LIST_DIR}/route.cpp
  ${CMAKE_CURRENT_LIST_DIR}/search.cpp
  ${CMAKE_CURRENT_LIST_DIR}/setup.cpp
  ${CMAKE_CURRENT_LIST_DIR}/start.cpp
  ${CMAKE_CURRENT_LIST_DIR}/strip_plane.cpp)
