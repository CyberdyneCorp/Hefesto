# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# plugin/io: importer and exporter registry, host streams, atomic output
# (openspec/changes/m13-plugins design D3). Owner: IO; created empty by
# SCAFFOLD. Add this module's files here; never edit plugin/sources.cmake.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/format_registry.cpp
  ${CMAKE_CURRENT_LIST_DIR}/install.cpp
  ${CMAKE_CURRENT_LIST_DIR}/streams.cpp
)
