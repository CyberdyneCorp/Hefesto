# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of reliability/ir, included by src/core/src/reliability/sources.cmake.
# Owner: IR. Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/analysis.cpp
  ${CMAKE_CURRENT_LIST_DIR}/cosim.cpp
  ${CMAKE_CURRENT_LIST_DIR}/loads.cpp
  ${CMAKE_CURRENT_LIST_DIR}/run.cpp
  ${CMAKE_CURRENT_LIST_DIR}/supplies.cpp
  ${CMAKE_CURRENT_LIST_DIR}/supply.cpp)
