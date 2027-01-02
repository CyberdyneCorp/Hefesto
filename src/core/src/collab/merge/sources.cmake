# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of collab/merge, included by src/core/src/collab/sources.cmake.
# Owner: MERGE (openspec/changes/m10-diff-collab/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/merge.cpp
  ${CMAKE_CURRENT_LIST_DIR}/paint_merge.cpp
  ${CMAKE_CURRENT_LIST_DIR}/records_merge.cpp
  ${CMAKE_CURRENT_LIST_DIR}/resolve.cpp
  ${CMAKE_CURRENT_LIST_DIR}/result_writer.cpp
  ${CMAKE_CURRENT_LIST_DIR}/sidecar.cpp
  ${CMAKE_CURRENT_LIST_DIR}/technology.cpp)
