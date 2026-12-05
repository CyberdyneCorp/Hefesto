# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/block/pins (the LEF summary and pin mapping),
# included by digital/sources.cmake.
# Owner: IMPORT.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/pins.cpp)
