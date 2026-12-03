# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of schem/lvs (schematic-driven LVS and its cross-probing; M9 R9,
# openspec/changes/m9-lvs-simulation task 16.3), included by
# src/core/src/schem/sources.cmake. Owner: SCHEM (M9 R9). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/lvs_option.cpp
  ${CMAKE_CURRENT_LIST_DIR}/schematic_lvs.cpp)
