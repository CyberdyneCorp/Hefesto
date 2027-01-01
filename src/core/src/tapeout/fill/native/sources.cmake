# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/fill/native (native lattice fill),
# included by src/core/src/tapeout/fill/sources.cmake.
# Owner: NATIVE (openspec/changes/m13-tapeout-fill/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/lattice.cpp
  ${CMAKE_CURRENT_LIST_DIR}/native.cpp)
