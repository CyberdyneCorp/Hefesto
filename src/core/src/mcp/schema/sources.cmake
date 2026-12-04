# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# mcp/schema: the JSON Schema subset validator (m11-agent-mcp-server design
# D8). Owner: TOOLS root (CORE workstream).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/validate.cpp)
