# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/signoff/report (run folders, latest.json and the three report files),
# included by src/core/src/tapeout/signoff/sources.cmake.
# Owner: REPORT (openspec/changes/m13-tapeout-signoff/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/folder.cpp
  ${CMAKE_CURRENT_LIST_DIR}/results_json.cpp
  ${CMAKE_CURRENT_LIST_DIR}/results_text.cpp)
