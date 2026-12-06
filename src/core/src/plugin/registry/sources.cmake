# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of plugin/registry (discovery, resolution, lifecycle, the `plugin`
# command), included by src/core/src/plugin/sources.cmake. Owner: LOADER
# (m13-plugins design D3).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/install.cpp
  ${CMAKE_CURRENT_LIST_DIR}/discovery.cpp
  ${CMAKE_CURRENT_LIST_DIR}/native_instance.cpp
  ${CMAKE_CURRENT_LIST_DIR}/plugin_command.cpp
  ${CMAKE_CURRENT_LIST_DIR}/resolve.cpp
  ${CMAKE_CURRENT_LIST_DIR}/runtime.cpp)
