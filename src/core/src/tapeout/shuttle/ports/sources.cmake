# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# tapeout/shuttle/ports: the sign-off, seal-ring and fill ports, their stubs
# and the scripted test ports (openspec/changes/m13-tapeout-shuttle/design.md
# D4). Owner: SCAFFOLD; INTEGRATION adds the adapters here (R3).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/scripted_ports.cpp
  ${CMAKE_CURRENT_LIST_DIR}/stub_ports.cpp)
