# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto-cli: the headless command-line tool (capability hefesto-architecture,
# requirement "Headless command-line tool"). Linux and macOS only.
# Owner: workstream "Core & CLI" (openspec/changes/m0-foundations/design.md D2).

# Everything but main(), so unit tests can link the CLI logic.
add_library(hefesto_cli_lib STATIC
  app.cpp
  interactive.cpp
  options.cpp
  tcl_lines.cpp)
target_include_directories(hefesto_cli_lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(hefesto_cli_lib PUBLIC hefesto::core hefesto::platform_posix hefesto::platform_net)
hefesto_set_warnings(hefesto_cli_lib)

add_executable(hefesto-cli
  main.cpp)
target_link_libraries(hefesto-cli PRIVATE hefesto_cli_lib)
hefesto_set_warnings(hefesto-cli)

# hefesto-extcheck: the standalone extcheck (openspec/changes/archive/2026-11-30-m7-extraction
# design.md D2, D15; Open Question 6 (a)). Owner: SIM (the target);
# INTEGRATION (install and packaging, design D20).
add_subdirectory(extcheck)

# M8-D10 (approved 2026-11-23; openspec/changes/m8-schematic design D8): the
# default CAD_ROOT is the install root holding the executable, so the
# schematic system library (<CAD_ROOT>/assets/schematic = XSCHEM_SHAREDIR)
# is copied next to hefesto-cli in a build tree and installed under the
# prefix (<prefix>/bin/hefesto-cli finds <prefix>/assets/schematic).
add_custom_command(TARGET hefesto-cli POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${PROJECT_SOURCE_DIR}/assets/schematic" "$<TARGET_FILE_DIR:hefesto-cli>/assets/schematic"
  VERBATIM)
install(DIRECTORY "${PROJECT_SOURCE_DIR}/assets/schematic" DESTINATION assets)

# PLATFORM (m9-lvs-simulation task 5.3): the POSIX worker host
# (platform::WorkerHost; hefesto-architecture "Long-lived worker processes"),
# a library of its own so the desktop shell installs the same host (M9 R10).
add_library(hefesto_worker_host_posix STATIC worker_host_posix.cpp)
target_include_directories(hefesto_worker_host_posix PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(hefesto_worker_host_posix PUBLIC hefesto::core PRIVATE hefesto::platform_posix)
hefesto_set_warnings(hefesto_worker_host_posix)
target_link_libraries(hefesto_cli_lib PUBLIC hefesto_worker_host_posix)

# CLI (m11-agent-mcp-server task 10.2, design D13): `hefesto-cli mcp`, the
# headless MCP server.
target_sources(hefesto_cli_lib PRIVATE mcp_command.cpp mcp_stdio.cpp)

target_sources(hefesto_cli_lib PRIVATE signoff_mode.cpp external_tool_runner_posix.cpp)

# DIFF (m10-diff-collab task 4.8, design D6): `hefesto-cli diff` and the git
# diff driver.
target_sources(hefesto_cli_lib PRIVATE collab_diff.cpp)

# MERGE (m10-diff-collab tasks 5.5, 5.6, 5.8, design D7): `hefesto-cli merge`
# (the git merge driver) and `hefesto-cli git setup`.
target_sources(hefesto_cli_lib PRIVATE collab_merge.cpp collab_git_setup.cpp)

# CLI (m11-agent-mcp-server task 11.3, design D14): `hefesto-cli mcp --attach`,
# the stdio bridge to a desktop session's MCP endpoint.
target_sources(hefesto_cli_lib PRIVATE mcp_attach.cpp)

# LOADER (m13-plugins tasks 6.5-6.8, design D7, D8): plugins in hefesto-cli
# (the flags, the `plugin` argv mode, the POSIX native loader) and the
# built-in plugin table generated from HEFESTO_BUILTIN_PLUGINS (empty by
# default; Desktop 1.0 ships none, Q-PLUGIN-26).
target_sources(hefesto_cli_lib PRIVATE plugin_loader_posix.cpp plugin_mode.cpp plugin_breadcrumb_posix.cpp)
target_link_libraries(hefesto_cli_lib PRIVATE ${CMAKE_DL_LIBS})
include("${PROJECT_SOURCE_DIR}/src/core/src/plugin/loader/builtin_table.cmake")
hefesto_builtin_plugin_table(hefesto_cli_lib PLUGINS ${HEFESTO_BUILTIN_PLUGINS})
