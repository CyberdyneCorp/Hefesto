# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/signoff/xml (the XML pull reader shared by .lyp and .lyrdb),
# included by src/core/src/tapeout/signoff/sources.cmake.
# Owner: LAYERS (openspec/changes/m13-tapeout-signoff/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/pull_reader.cpp)
