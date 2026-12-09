# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/signoff/session (the sign-off session, Magic DRC and antenna items; scaffold stubs (drc/ and antenna/ add their own sources.cmake when they land)),
# included by src/core/src/tapeout/signoff/sources.cmake.
# Owner: ENGINE (openspec/changes/m13-tapeout-signoff/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/session.cpp
  ${CMAKE_CURRENT_LIST_DIR}/evaluators.cpp)
