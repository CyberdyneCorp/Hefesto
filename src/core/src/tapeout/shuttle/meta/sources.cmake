# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/shuttle/meta (the info.yaml YAML subset and the Tiny
# Tapeout metadata model), included by src/core/src/tapeout/shuttle/sources.cmake
# when present. Owner: META (openspec/changes/m13-tapeout-shuttle/design.md D3).
# meta/ihp/ (doc/info.json, Q-TAPEOUT-31) lands in round 2.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/yaml/scalar.cpp
  ${CMAKE_CURRENT_LIST_DIR}/yaml/scanner.cpp
  ${CMAKE_CURRENT_LIST_DIR}/yaml/document.cpp
  ${CMAKE_CURRENT_LIST_DIR}/tinytapeout/info_yaml.cpp
  ${CMAKE_CURRENT_LIST_DIR}/ihp/info_json.cpp)
