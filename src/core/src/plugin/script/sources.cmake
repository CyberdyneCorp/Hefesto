# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# plugin/script: script plugin interpreters, the hefesto::plugin Tcl
# namespace, per-plugin time limits and memory accounting
# (openspec/changes/m13-plugins design D3, D19). Owner: SCRIPT. Add this
# module's files here; never edit plugin/sources.cmake. The memory account
# needs Tcl patch 0003 (cmake/Tcl.cmake).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/install.cpp
  ${CMAKE_CURRENT_LIST_DIR}/limits.cpp
  ${CMAKE_CURRENT_LIST_DIR}/policy.cpp
  ${CMAKE_CURRENT_LIST_DIR}/script_plugin.cpp
  ${CMAKE_CURRENT_LIST_DIR}/tcl_api.cpp
)
