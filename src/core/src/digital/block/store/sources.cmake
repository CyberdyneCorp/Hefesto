# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/block/store (the block store: index, lazy load, the H1 resolver),
# included by digital/sources.cmake.
# Owner: BLOCK.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/store.cpp)
