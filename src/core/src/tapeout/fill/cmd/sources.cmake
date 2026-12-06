# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/fill/cmd (the fillgen and density commands),
# included by src/core/src/tapeout/fill/sources.cmake.
# Owner: COMMANDS (openspec/changes/m13-tapeout-fill/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/commands.cpp
  ${CMAKE_CURRENT_LIST_DIR}/density_command.cpp
  ${CMAKE_CURRENT_LIST_DIR}/fillgen_command.cpp)
