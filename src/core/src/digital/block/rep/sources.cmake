# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/block/rep (the abstract and full representations),
# included by digital/sources.cmake.
# Owner: IMPORT.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/held.cpp
  ${CMAKE_CURRENT_LIST_DIR}/rep.cpp)
