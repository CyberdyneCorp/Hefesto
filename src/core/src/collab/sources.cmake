# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of the collab area (layout diff, merge, git and sync;
# openspec/changes/m10-diff-collab/design.md D3), included by
# src/core/CMakeLists.txt. Each module directory has its own sources.cmake,
# owned by its workstream:
#   snapshot/  SNAPSHOT  (cell-file reader, common grid, in-memory writer path)
#   regions/   DIFF      (canonical regions, boolean operations, components)
#   diff/      DIFF      (paint XOR, keyed comparisons, scopes)
#   report/    DIFF      (JSON schema 1 and the text form)
#   cmd/       DIFF      (`diff`, side specifiers)
#   merge/     MERGE     (three-way merge; R2)
#   git/       GIT       (git service interface; R3)
# Add files to your module's sources.cmake; never edit this file.
# Backend-free core code: no GPU, UI, Raven or process header
# (scripts/check_core_includes.py).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/codes.cpp
  ${CMAKE_CURRENT_LIST_DIR}/not_implemented.cpp)

# codes.cpp pulls the fragments in with #include, which a compiler cache in
# direct mode tracks; nothing else to declare.

foreach(_collab_module IN ITEMS snapshot regions diff report cmd merge git)
  include("${CMAKE_CURRENT_LIST_DIR}/${_collab_module}/sources.cmake")
endforeach()
