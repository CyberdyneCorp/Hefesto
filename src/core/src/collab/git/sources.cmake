# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of collab/git, included by src/core/src/collab/sources.cmake.
# Owner: GIT (openspec/changes/m10-diff-collab/design.md D3). Add new files here.

# The service, its argument vectors and its parsers; git itself runs through
# platform::ProcessRunner, whose POSIX implementation is in
# src/platform_posix/.
target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/git_service.cpp
  ${CMAKE_CURRENT_LIST_DIR}/git_text.cpp)
