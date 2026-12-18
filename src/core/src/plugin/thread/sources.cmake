# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# plugin/thread: post_command, submit_task over platform::TaskExecutor, the
# long-callback timer (openspec/changes/m13-plugins design D3, D9).
# Owner: THREAD. Add this module's files here; never edit plugin/sources.cmake.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/install.cpp
  ${CMAKE_CURRENT_LIST_DIR}/threads.cpp
)
