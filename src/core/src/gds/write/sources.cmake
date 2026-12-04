# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of gds/write (the GDS writer, verbatim copy and full dump),
# included by src/core/src/gds/sources.cmake.
# Owner: GDSW (openspec/changes/archive/2026-11-24-m5-mask-gds-cif/design.md D1/D2), except
# vendor_oasis.{hpp,cpp}: OASW (openspec/changes/archive/2026-11-22-m6-lef-def-oasis/design.md
# D2, D17). Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/dump.cpp
  ${CMAKE_CURRENT_LIST_DIR}/emit.cpp
  ${CMAKE_CURRENT_LIST_DIR}/labels.cpp
  ${CMAKE_CURRENT_LIST_DIR}/labels_sort.cpp
  ${CMAKE_CURRENT_LIST_DIR}/labels_text.cpp
  ${CMAKE_CURRENT_LIST_DIR}/library.cpp
  ${CMAKE_CURRENT_LIST_DIR}/merge.cpp
  ${CMAKE_CURRENT_LIST_DIR}/merge_plane.cpp
  ${CMAKE_CURRENT_LIST_DIR}/merge_rings.cpp
  ${CMAKE_CURRENT_LIST_DIR}/names.cpp
  ${CMAKE_CURRENT_LIST_DIR}/references.cpp
  ${CMAKE_CURRENT_LIST_DIR}/subtree.cpp
  ${CMAKE_CURRENT_LIST_DIR}/tiles.cpp
  ${CMAKE_CURRENT_LIST_DIR}/vendor.cpp
  ${CMAKE_CURRENT_LIST_DIR}/vendor_oasis.cpp
  ${CMAKE_CURRENT_LIST_DIR}/write.cpp
  ${CMAKE_CURRENT_LIST_DIR}/validators.cpp)  # hook H4 (m10-digital-flow design D3)
