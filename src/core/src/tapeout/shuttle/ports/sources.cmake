# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# tapeout/shuttle/ports: the sign-off, seal-ring and fill ports, their stubs
# and the scripted test ports (openspec/changes/m13-tapeout-shuttle/design.md
# D4). Owner: SCAFFOLD; INTEGRATION added the adapters (round 3, task 11.1):
# the sign-off checklist and seal-ring adapters and the session ports; the
# fill adapter followed in round 4.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/fill_adapter.cpp
  ${CMAKE_CURRENT_LIST_DIR}/scripted_ports.cpp
  ${CMAKE_CURRENT_LIST_DIR}/sealring_adapter.cpp
  ${CMAKE_CURRENT_LIST_DIR}/session_ports.cpp
  ${CMAKE_CURRENT_LIST_DIR}/signoff_adapter.cpp
  ${CMAKE_CURRENT_LIST_DIR}/stub_ports.cpp)
