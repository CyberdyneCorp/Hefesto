# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# plugin/abi: host function tables, struct readers, negotiation, provisional build id, hf_str checks
# (openspec/changes/m13-plugins design D3). Owner: ABI; created empty by
# SCAFFOLD. Add this module's files here; never edit plugin/sources.cmake.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/deprecation.cpp
  ${CMAKE_CURRENT_LIST_DIR}/host_api.cpp
  ${CMAKE_CURRENT_LIST_DIR}/host_installers.cpp
  ${CMAKE_CURRENT_LIST_DIR}/install.cpp
  ${CMAKE_CURRENT_LIST_DIR}/negotiate.cpp
  ${CMAKE_CURRENT_LIST_DIR}/plugin_slot.cpp
  ${CMAKE_CURRENT_LIST_DIR}/strings.cpp)
