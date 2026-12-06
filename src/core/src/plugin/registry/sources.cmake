# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# plugin/registry: plugin set, states, discovery, dependency resolution, load order, safe mode, the plugin command
# (openspec/changes/m13-plugins design D3). Owner: LOADER; created empty by
# SCAFFOLD. Add this module's files here; never edit plugin/sources.cmake.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/install.cpp)
