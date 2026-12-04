# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of mcp/tools/read (the `read` tools), included by
# src/core/src/mcp/tools/sources.cmake.
# Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/read_tools.cpp
  ${CMAKE_CURRENT_LIST_DIR}/region.cpp
  ${CMAKE_CURRENT_LIST_DIR}/rule_table.cpp
  ${CMAKE_CURRENT_LIST_DIR}/views.cpp)
