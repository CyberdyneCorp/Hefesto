# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of plugin/io (openspec/changes/m13-plugins design D3).
# Owner: IO. Included by plugin/sources.cmake.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/format_registry.cpp
  ${CMAKE_CURRENT_LIST_DIR}/streams.cpp
)
