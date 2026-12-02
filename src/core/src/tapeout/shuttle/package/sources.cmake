# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# tapeout/shuttle/package: path templates, target folder and atomic writer
# (fs/), assembly and companion views (views/), manifest and .zip
# (archive/), validation and readiness (validate/), export_package
# (openspec/changes/m13-tapeout-shuttle/design.md D7-D9). Owner: PACKAGE
# (created by SCAFFOLD with stubs answering CORE-NOTIMPL-011).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/archive/manifest.cpp
  ${CMAKE_CURRENT_LIST_DIR}/archive/zip.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export.cpp
  ${CMAKE_CURRENT_LIST_DIR}/fs/atomic_writer.cpp
  ${CMAKE_CURRENT_LIST_DIR}/fs/paths.cpp
  ${CMAKE_CURRENT_LIST_DIR}/fs/target.cpp
  ${CMAKE_CURRENT_LIST_DIR}/validate/readiness.cpp
  ${CMAKE_CURRENT_LIST_DIR}/validate/validate.cpp
  ${CMAKE_CURRENT_LIST_DIR}/views/assemble.cpp
  ${CMAKE_CURRENT_LIST_DIR}/views/verilog.cpp)
