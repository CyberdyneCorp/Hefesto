# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/sealring/sky130. Owner: SKY
# (openspec/changes/m13-tapeout-sealring/design.md D3).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/dims.cpp
  ${CMAKE_CURRENT_LIST_DIR}/generate.cpp
  ${CMAKE_CURRENT_LIST_DIR}/private_session.cpp
  ${CMAKE_CURRENT_LIST_DIR}/templates.cpp)
