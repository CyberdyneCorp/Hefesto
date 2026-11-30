# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of view3d/overlay (overlay datasets and color maps),
# included by src/core/src/view3d/sources.cmake.
# Owner: OVERLAY (P3) (openspec/changes/m10-3d-view/design.md D2/D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/overlay.cpp
  ${CMAKE_CURRENT_LIST_DIR}/legend.cpp
  ${CMAKE_CURRENT_LIST_DIR}/geometry.cpp
  ${CMAKE_CURRENT_LIST_DIR}/internal.cpp
  ${CMAKE_CURRENT_LIST_DIR}/capacitance.cpp
  ${CMAKE_CURRENT_LIST_DIR}/resistance.cpp
  ${CMAKE_CURRENT_LIST_DIR}/record_gate.cpp
  ${CMAKE_CURRENT_LIST_DIR}/field.cpp
  ${CMAKE_CURRENT_LIST_DIR}/sim_field.cpp
  ${CMAKE_CURRENT_LIST_DIR}/reliability_source.cpp)
