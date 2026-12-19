# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/signoff/view (the Sign-off panel view model; scaffold stub),
# included by src/core/src/tapeout/signoff/sources.cmake.
# Owner: SHELL (openspec/changes/m13-tapeout-signoff/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/marker_overlay.cpp
  ${CMAKE_CURRENT_LIST_DIR}/panel_session.cpp
  ${CMAKE_CURRENT_LIST_DIR}/panel_model.cpp)
