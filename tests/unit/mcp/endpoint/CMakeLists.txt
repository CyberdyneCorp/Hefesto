# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# ENDPOINT tests (m11-agent-mcp-server tasks 11.1, 11.2, 14.6): the local
# socket of platform_posix, McpEndpoint with the headless desktop test host
# (fake UI loop, fake approver, fake clock), and the replay of the MCP-DESK
# and desktop MCP-SAFE goldens under tests/golden/AGENT/mcp/. Their own
# executable: they link hefesto::mcp_endpoint (platform_posix), which the
# core-only hefesto_mcp_tests does not. Owner: ENDPOINT.

file(GLOB _endpoint_test_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp")
list(SORT _endpoint_test_sources)
hefesto_add_unit_test(hefesto_mcp_endpoint_tests SOURCES ${_endpoint_test_sources} LIBS hefesto::mcp_endpoint)
target_compile_definitions(hefesto_mcp_endpoint_tests PRIVATE
  HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  HEFESTO_GOLDEN_MCP_DIR="${PROJECT_SOURCE_DIR}/tests/golden/AGENT/mcp")
target_include_directories(hefesto_mcp_endpoint_tests PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/unit/common"
  "${PROJECT_SOURCE_DIR}/tests/unit/mcp")
