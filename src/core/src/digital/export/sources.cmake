# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/export (macro package, Verilog black box, pre-export checks),
# included by digital/sources.cmake.
# Owner: MIXED.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/export.cpp
  ${CMAKE_CURRENT_LIST_DIR}/symbol.cpp)
