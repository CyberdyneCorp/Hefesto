# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of mcp/tools/read (the `read` tools), included by
# src/core/src/mcp/tools/sources.cmake. The tool catalogue (catalogue/,
# descriptors and shared tool support, owned by the same workstream) is
# included from here, since tools/sources.cmake lists only the class
# directories.
# Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/read_tools.cpp
  ${CMAKE_CURRENT_LIST_DIR}/region.cpp
  ${CMAKE_CURRENT_LIST_DIR}/rule_table.cpp
  ${CMAKE_CURRENT_LIST_DIR}/views.cpp)

include("${CMAKE_CURRENT_LIST_DIR}/../catalogue/sources.cmake")
