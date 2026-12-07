# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# mcp/server: lifecycle, method table, call queue, cancellation, progress,
# logging, cursors (m11-agent-mcp-server design D6, D7).
# Owner: PROTO (CORE workstream).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/audit_sink.cpp
  ${CMAKE_CURRENT_LIST_DIR}/call_control.cpp
  ${CMAKE_CURRENT_LIST_DIR}/call_queue.cpp
  ${CMAKE_CURRENT_LIST_DIR}/cursor.cpp
  ${CMAKE_CURRENT_LIST_DIR}/progress.cpp
  ${CMAKE_CURRENT_LIST_DIR}/resource_provider.cpp
  ${CMAKE_CURRENT_LIST_DIR}/server.cpp
  ${CMAKE_CURRENT_LIST_DIR}/server_methods.cpp
  ${CMAKE_CURRENT_LIST_DIR}/subscriptions.cpp)

# The initialize result's `instructions` (design D6) is compiled in from
# instructions.txt as a raw string literal.
file(READ "${CMAKE_CURRENT_LIST_DIR}/instructions.txt" _mcp_instructions)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/mcp/instructions_text.inc"
     CONTENT "R\"HEFESTO_MCP(${_mcp_instructions})HEFESTO_MCP\"\n" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/instructions.txt")
target_include_directories(hefesto_core PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
