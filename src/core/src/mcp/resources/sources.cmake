# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of mcp/resources (the hefesto:// resources), included by
# src/core/src/mcp/sources.cmake.
# Owner: TOOLS round 1, RES (openspec/changes/m11-agent-mcp-server design D3).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/catalogue.cpp
  ${CMAKE_CURRENT_LIST_DIR}/change_tracker.cpp
  ${CMAKE_CURRENT_LIST_DIR}/results.cpp)
