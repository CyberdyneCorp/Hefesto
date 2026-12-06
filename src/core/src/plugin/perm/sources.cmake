# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# plugin/perm: permissions, grant and state store, built-in command classes
# (openspec/changes/m13-plugins design D3). Owner: PERM; created empty by
# SCAFFOLD. Add this module's files here; never edit plugin/sources.cmake.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/command_class.cpp
  ${CMAKE_CURRENT_LIST_DIR}/install.cpp
  ${CMAKE_CURRENT_LIST_DIR}/permission.cpp
  ${CMAKE_CURRENT_LIST_DIR}/require.cpp
  ${CMAKE_CURRENT_LIST_DIR}/state_store.cpp)
