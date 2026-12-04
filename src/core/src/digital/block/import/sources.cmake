# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/block/import (import sources, MACROS entries, view inference, copy),
# included by digital/sources.cmake.
# Owner: IMPORT.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/import.cpp
  ${CMAKE_CURRENT_LIST_DIR}/macros.cpp)
