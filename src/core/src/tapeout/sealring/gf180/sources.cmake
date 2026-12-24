# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/sealring/gf180. Owner: GF
# (openspec/changes/m13-tapeout-sealring/design.md D3).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/gf180.cpp
  ${CMAKE_CURRENT_LIST_DIR}/ring.cpp)
