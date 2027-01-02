# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/fill/density (window coverage, the sky130 stepped check, rule sets, windows, boundary),
# included by src/core/src/tapeout/fill/sources.cmake when present.
# Owner: COVERAGE (6.1-6.2), RULES (6.3-6.5) (openspec/changes/m13-tapeout-fill/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/check.cpp
  ${CMAKE_CURRENT_LIST_DIR}/coverage.cpp
  ${CMAKE_CURRENT_LIST_DIR}/rules.cpp
  ${CMAKE_CURRENT_LIST_DIR}/stepped.cpp
  ${CMAKE_CURRENT_LIST_DIR}/stepped_run.cpp
  ${CMAKE_CURRENT_LIST_DIR}/style_layers.cpp)
