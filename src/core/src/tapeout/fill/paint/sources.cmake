# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/fill/paint (the gf180mcu metfill paint flow),
# included by src/core/src/tapeout/fill/sources.cmake.
# Owner: GFFILL (openspec/changes/m13-tapeout-fill/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/painted.cpp)
