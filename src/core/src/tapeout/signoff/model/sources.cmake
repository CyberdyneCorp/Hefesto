# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/signoff/model (the run model types and the JSON input helpers),
# included by src/core/src/tapeout/signoff/sources.cmake.
# Owner: MODEL (openspec/changes/m13-tapeout-signoff/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/json_text.cpp
  ${CMAKE_CURRENT_LIST_DIR}/types.cpp)
