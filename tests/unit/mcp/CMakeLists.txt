# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of the mcp area (openspec/changes/m11-agent-mcp-server design
# D3): one executable hefesto_mcp_tests from every *_test.cpp under this
# directory, subdirectories included, so each workstream adds its tests as
# files in its own subdirectory (json/, rpc/, server/, schema/, tools_core/,
# args/, hook/ by CORE; read/, edit/, run/, resources/, safety/, ... by the
# others) without editing this file. A subdirectory that needs its own
# executable (shell/) has a CMakeLists.txt, added below when it exists.
# Owner: SCAFFOLD (CORE workstream, round 1). Never edit for new tests.

file(GLOB_RECURSE _mcp_test_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp")
list(FILTER _mcp_test_sources EXCLUDE REGEX "/shell/")
list(FILTER _mcp_test_sources EXCLUDE REGEX "/endpoint/")  # ENDPOINT: own executable (below)
list(SORT _mcp_test_sources)
hefesto_add_unit_test(hefesto_mcp_tests SOURCES ${_mcp_test_sources} LIBS hefesto::core)
target_compile_definitions(hefesto_mcp_tests PRIVATE
  HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  HEFESTO_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data/mcp")
target_include_directories(hefesto_mcp_tests PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/unit/common"
  "${PROJECT_SOURCE_DIR}/tests/unit/mcp")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/shell/CMakeLists.txt")
  add_subdirectory(shell)
endif()

# ENDPOINT (m11-agent-mcp-server round 2): the local socket and McpEndpoint
# tests link hefesto::mcp_endpoint (POSIX hosts only).
if(TARGET hefesto::mcp_endpoint)
  add_subdirectory(endpoint)
endif()
