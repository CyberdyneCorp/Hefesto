# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/reports (report readers and mapping to layout),
# included by digital/sources.cmake.
# Owner: RESULTS.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/text_util.cpp
  ${CMAKE_CURRENT_LIST_DIR}/drc_readers.cpp
  ${CMAKE_CURRENT_LIST_DIR}/klayout_report.cpp
  ${CMAKE_CURRENT_LIST_DIR}/lvs_report.cpp
  ${CMAKE_CURRENT_LIST_DIR}/report_file.cpp
  ${CMAKE_CURRENT_LIST_DIR}/mapping.cpp)
