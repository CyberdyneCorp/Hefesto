# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of plugin/loader (dependency readers, the Q-PLUGIN-10 plan, the
# system allow lists), included by src/core/src/plugin/sources.cmake. The
# built-in table is generated per executable (builtin_table.cmake), never
# compiled into the core. Owner: LOADER (m13-plugins design D3).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/install.cpp
  ${CMAKE_CURRENT_LIST_DIR}/dependencies.cpp
  ${CMAKE_CURRENT_LIST_DIR}/native_plan.cpp
  ${CMAKE_CURRENT_LIST_DIR}/system_libs.cpp)
