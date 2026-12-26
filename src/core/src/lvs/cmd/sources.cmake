# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of lvs/cmd (the lvs command, sources, result model and cross-probing),
# included by src/core/src/lvs/sources.cmake.
# Owner: LVSCMD (openspec/changes/m9-lvs-simulation/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/commands.cpp
  ${CMAKE_CURRENT_LIST_DIR}/console.cpp
  ${CMAKE_CURRENT_LIST_DIR}/console_compare.cpp
  ${CMAKE_CURRENT_LIST_DIR}/console_log.cpp
  ${CMAKE_CURRENT_LIST_DIR}/lvs_command.cpp
  ${CMAKE_CURRENT_LIST_DIR}/probe.cpp
  ${CMAKE_CURRENT_LIST_DIR}/run_host.cpp
  ${CMAKE_CURRENT_LIST_DIR}/sources.cpp
  ${CMAKE_CURRENT_LIST_DIR}/view_model.cpp
  # M9 R9: LVSCMD's matched-name fill, called once from lvs/hier/run.cpp
  # (listed here so that lvs/hier/sources.cmake stays CORE's alone).
  ${CMAKE_CURRENT_LIST_DIR}/../hier/partners.cpp)
