# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of ops/cmd (the operations commands and hefesto-cli entry points;
# hefesto/ops/cmd/{commands,cli,project}.hpp), included by
# ops/sources.cmake. One file per workstream:
#   crashreport_cmd.cpp  CRASH      `crashreport`, --crash-reports
#   update_cmd.cpp       UPDATE     `updates`, --check-updates
#   preferences_cmd.cpp  CONSENT    `preferences` (desktop consent screens)
#   telemetry_cmd.cpp    TELEMETRY  `telemetry`, --telemetry (stub until round 2)
#   sysreq_cli.cpp       SYSREQ     --check-system (stub until round 2)
#   project*.cpp         PROJECT    `project`, --new-project (globbed, so
#                                   PROJECT adds files without editing this one)
#
# Owner: SCAFFOLD.

file(GLOB _ops_project_cmd_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/project*.cpp")
list(SORT _ops_project_cmd_sources)

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/crashreport_cmd.cpp
  ${CMAKE_CURRENT_LIST_DIR}/preferences_cmd.cpp
  ${CMAKE_CURRENT_LIST_DIR}/sysreq_cli.cpp
  ${CMAKE_CURRENT_LIST_DIR}/telemetry_cmd.cpp
  ${CMAKE_CURRENT_LIST_DIR}/update_cmd.cpp
  ${_ops_project_cmd_sources})
