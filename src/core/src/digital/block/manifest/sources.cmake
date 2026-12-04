# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/block/manifest (the manifest types, reader and writer, path and name rules),
# included by digital/sources.cmake.
# Owner: BLOCK.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/manifest.cpp)
