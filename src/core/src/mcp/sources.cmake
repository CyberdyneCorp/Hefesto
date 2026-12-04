# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of the mcp area (the MCP server for external agents,
# openspec/changes/m11-agent-mcp-server design D3), included by
# src/core/CMakeLists.txt. Each module directory has its own sources.cmake,
# owned by its workstream and included here only once it exists:
#   json/ rpc/ server/   PROTO       (CORE workstream, round 1)
#   schema/ tools/       TOOLS root  (CORE workstream, round 1; tools/
#                        includes read/, edit/, run/, image/ itself)
#   resources/           RES
#   safety/              SAFETY
#   scratch/             SCRATCH
# Add files to your module's sources.cmake; never edit this file.
# Backend-free core code: no GPU, UI, Raven, socket or process header
# (scripts/check_core_includes.py).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/codes.cpp)

# hefesto/mcp/json/json.hpp exposes nlohmann's ordered_json as the MCP value
# type (design D4), so the header-only library is part of the core's public
# interface for the MCP headers' users (the CLI, the shell, the tests).
target_link_libraries(hefesto_core PUBLIC nlohmann_json::nlohmann_json)

foreach(_mcp_module IN ITEMS json rpc server schema tools resources safety scratch)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_mcp_module}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_mcp_module}/sources.cmake")
  endif()
endforeach()
