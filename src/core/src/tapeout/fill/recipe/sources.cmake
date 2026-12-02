# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/fill/recipe (recipe and rule-set data),
# included by src/core/src/tapeout/fill/sources.cmake.
# Owner: RECIPE (openspec/changes/m13-tapeout-fill/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/limits.cpp
  ${CMAKE_CURRENT_LIST_DIR}/catalog.cpp)
