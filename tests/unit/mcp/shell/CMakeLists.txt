# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# View-model tests of the MCP desktop screens (tests/unit/mcp/shell/;
# openspec/changes/m11-agent-mcp-server tasks 17.2-17.4, design D19). Owner:
# SHELL. The Agent menu, its window commands and the status chip; the MCP
# Server sheet; the approval card, the desktop approver and its audit
# decorator (with the round-1 tool session of ../parity/mcp_fixture.hpp);
# the MCP Activity panel over real audit files; the scratch review; the
# touched-region highlight. Headless, over fake ports. Desktop builds only
# (the view models live in hefesto_shell_desktop).

if(TARGET hefesto_shell_desktop)
  hefesto_add_unit_test(hefesto_mcp_shell_tests
    SOURCES
      mcp_activity_test.cpp
      mcp_agent_menu_test.cpp
      mcp_approval_test.cpp
      mcp_desktop_flow_test.cpp
      mcp_highlight_test.cpp
      mcp_scratch_test.cpp
      mcp_sheet_test.cpp
      mcp_window_wiring_test.cpp
    LIBS
      hefesto::shell_desktop)
  target_include_directories(hefesto_mcp_shell_tests PRIVATE
    "${PROJECT_SOURCE_DIR}/tests/unit/common"
    "${PROJECT_SOURCE_DIR}/tests/unit/mcp")
endif()
