# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# mcp/json: JSON reading under limits, writing on one line, exact decimals
# (m11-agent-mcp-server design D6). Owner: PROTO (CORE workstream).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/decimal.cpp
  ${CMAKE_CURRENT_LIST_DIR}/json_reader.cpp
  ${CMAKE_CURRENT_LIST_DIR}/json_writer.cpp)
