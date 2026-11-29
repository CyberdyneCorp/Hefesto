# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of plot/cmd (the `plot` command and the plotted region),
# included by src/core/src/plot/sources.cmake.
# Owner: PLOTCMD (openspec/changes/m10-plot-route/design.md D3). Add new files here.
# svg_case.cpp is EXPORT's (the `plot svg` case, design D4).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/commands.cpp
  ${CMAKE_CURRENT_LIST_DIR}/region.cpp
  ${CMAKE_CURRENT_LIST_DIR}/svg_case.cpp)
