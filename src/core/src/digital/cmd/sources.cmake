# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/cmd (the block and flow commands),
# included by digital/sources.cmake.
# Owner: SCAFFOLD; one handler file per owner: block_store_cmds.cpp BLOCK/IMPORT,
# block_place_cmds.cpp PLACE, block_export_cmds.cpp MIXED, flow_cmds.cpp CONFIG/RUN/RESULTS.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/commands.cpp
  ${CMAKE_CURRENT_LIST_DIR}/block_store_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/block_place_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/block_export_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/flow_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/flow_config_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/flow_run_cmds.cpp
  ${CMAKE_CURRENT_LIST_DIR}/flow_results_cmds.cpp)
