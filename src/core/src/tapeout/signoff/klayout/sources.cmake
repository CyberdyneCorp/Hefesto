# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/signoff/klayout (KLayout deck invocation, .lyrdb import, sidecar, attach),
# included by src/core/src/tapeout/signoff/sources.cmake.
# Owner: KLAYOUT (openspec/changes/m13-tapeout-signoff/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/invocation.cpp
  ${CMAKE_CURRENT_LIST_DIR}/lyrdb.cpp
  ${CMAKE_CURRENT_LIST_DIR}/evaluator.cpp)
