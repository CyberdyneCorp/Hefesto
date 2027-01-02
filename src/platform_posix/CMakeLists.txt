# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto_platform_posix: POSIX host services that the core must not
# contain (scripts/check_core_includes.py): the fcntl() cell FileLockService,
# a cell FileHost with ownership, ctime and process liveness, and the
# posix_spawn ProcessRunner, and the folder of the running executable.
# Linked by the CLI and the desktop on Linux and macOS (not iPadOS, whose
# host provides its own). Added by the root CMakeLists.txt. Owners: CELL
# (lock service, file host), INTEGRATION (process runner, executable folder,
# build).
#
# Guarded so a directory configured on its own can still add it.
if(TARGET hefesto_platform_posix)
  return()
endif()

add_library(hefesto_platform_posix STATIC
  ${CMAKE_CURRENT_LIST_DIR}/src/executable.cpp
  ${CMAKE_CURRENT_LIST_DIR}/src/file_host.cpp
  ${CMAKE_CURRENT_LIST_DIR}/src/lock_service.cpp
  ${CMAKE_CURRENT_LIST_DIR}/src/process_runner.cpp)
add_library(hefesto::platform_posix ALIAS hefesto_platform_posix)
target_include_directories(hefesto_platform_posix PUBLIC "${CMAKE_CURRENT_LIST_DIR}/include")
target_link_libraries(hefesto_platform_posix PUBLIC hefesto::core)
hefesto_set_warnings(hefesto_platform_posix)
target_sources(hefesto_platform_posix PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/flow_process_host.cpp)  # RUN (m10-digital-flow D9)

# SYNC (m10-diff-collab task 8.1): change detection of loaded files.
target_sources(hefesto_platform_posix PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/file_versions_posix.cpp)

# ENDPOINT (m11-agent-mcp-server task 11.1, design D14): the per-user Unix
# socket of the desktop MCP endpoint and its descriptor files.
target_sources(hefesto_platform_posix PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/local_socket.cpp)

# ENDPOINT (m11-agent-mcp-server task 11.2): McpEndpoint, the desktop
# session's MCP endpoint. Its source lives with the desktop shell, but it uses
# no window or GPU code, so it is a library of its own here: the desktop shell
# links it, and so do the headless test host and `hefesto-cli mcp --attach`'s
# tests, which build without the desktop.
add_library(hefesto_mcp_endpoint STATIC
  ${PROJECT_SOURCE_DIR}/src/shell/desktop/src/mcp_endpoint.cpp
  ${PROJECT_SOURCE_DIR}/src/shell/desktop/src/mcp_endpoint_adapter.cpp)
add_library(hefesto::mcp_endpoint ALIAS hefesto_mcp_endpoint)
target_include_directories(hefesto_mcp_endpoint PUBLIC
  "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src/shell/desktop/include>")
target_link_libraries(hefesto_mcp_endpoint PUBLIC hefesto::core hefesto::platform_posix)
hefesto_set_warnings(hefesto_mcp_endpoint)
