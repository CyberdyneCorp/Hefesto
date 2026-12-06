# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/netlist (LVS with black-boxed blocks, sign-off evidence),
# included by digital/sources.cmake.
# Owner: MIXED.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/netlist.cpp)
