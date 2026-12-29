# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of plow/rules (openspec/changes/m12-plowing design D3). Owner: ENGINE.
# The search primitives (tasks.md 6), the rule table and rules 1-23 (7.1-7.3).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/fixed.cpp
  ${CMAKE_CURRENT_LIST_DIR}/illegal.cpp
  ${CMAKE_CURRENT_LIST_DIR}/inside_sliver.cpp
  ${CMAKE_CURRENT_LIST_DIR}/outline.cpp
  ${CMAKE_CURRENT_LIST_DIR}/shadow.cpp
  ${CMAKE_CURRENT_LIST_DIR}/sliver.cpp
  ${CMAKE_CURRENT_LIST_DIR}/table.cpp
  ${CMAKE_CURRENT_LIST_DIR}/umbra.cpp
  ${CMAKE_CURRENT_LIST_DIR}/width.cpp)
