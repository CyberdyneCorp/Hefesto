# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of sim/cmd (the sim command),
# included by src/core/src/sim/sources.cmake.
# Owner: SIMCMD (openspec/changes/m9-lvs-simulation/design.md D3). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/job_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/job_store.cpp
  ${CMAKE_CURRENT_LIST_DIR}/meas_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/models.cpp
  ${CMAKE_CURRENT_LIST_DIR}/options.cpp
  ${CMAKE_CURRENT_LIST_DIR}/persist.cpp
  ${CMAKE_CURRENT_LIST_DIR}/runset_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/sim_command.cpp
  ${CMAKE_CURRENT_LIST_DIR}/testbench_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/viewer_cmds.cpp)
