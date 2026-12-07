# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of mcp/tools/run (the `run` tools of round 1), included by
# src/core/src/mcp/tools/sources.cmake.
# Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/lvs_tool.cpp
  ${CMAKE_CURRENT_LIST_DIR}/route_tool.cpp
  ${CMAKE_CURRENT_LIST_DIR}/run_tools.cpp
  ${CMAKE_CURRENT_LIST_DIR}/sim_tool.cpp)
