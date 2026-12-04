# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of mcp/tools/edit (the `edit` tools), included by
# src/core/src/mcp/tools/sources.cmake.
# Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/edit_tools.cpp)
