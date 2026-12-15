# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/results (summary, metrics, gates, logs, comparison),
# included by digital/sources.cmake.
# Owner: RESULTS.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/json_scan.cpp
  ${CMAKE_CURRENT_LIST_DIR}/metrics.cpp
  ${CMAKE_CURRENT_LIST_DIR}/summary.cpp
  ${CMAKE_CURRENT_LIST_DIR}/output.cpp
  ${CMAKE_CURRENT_LIST_DIR}/log.cpp
  ${CMAKE_CURRENT_LIST_DIR}/compare.cpp
  ${CMAKE_CURRENT_LIST_DIR}/layout.cpp)
