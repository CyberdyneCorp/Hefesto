# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# mcp/rpc: framing, the transport interface, JSON-RPC messages
# (m11-agent-mcp-server design D6). Owner: PROTO (CORE workstream).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/line_splitter.cpp
  ${CMAKE_CURRENT_LIST_DIR}/message.cpp
  ${CMAKE_CURRENT_LIST_DIR}/transport.cpp)
