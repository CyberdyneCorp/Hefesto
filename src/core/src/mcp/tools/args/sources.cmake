# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# mcp/tools/args: argument decoding (m11-agent-mcp-server design D10).
# Owner: TOOLS root (CORE workstream).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/decode.cpp)
