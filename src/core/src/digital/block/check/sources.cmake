# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/block/check (the GDS structure scan and consistency checks),
# included by digital/sources.cmake.
# Owner: IMPORT.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/check.cpp
  ${CMAKE_CURRENT_LIST_DIR}/netlist.cpp)
