# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/signoff/waivers (the waiver store),
# included by src/core/src/tapeout/signoff/sources.cmake.
# Owner: WAIVE (openspec/changes/m13-tapeout-signoff/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/waivers.cpp)
