# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of plugin/manifest (plugin.json, SemVer and ranges), included by
# src/core/src/plugin/sources.cmake. Owner: MANIFEST (m13-plugins design D3).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/install.cpp
  ${CMAKE_CURRENT_LIST_DIR}/bounded_json.cpp
  ${CMAKE_CURRENT_LIST_DIR}/manifest.cpp
  ${CMAKE_CURRENT_LIST_DIR}/semver.cpp)
