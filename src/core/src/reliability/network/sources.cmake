# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of reliability/network (analysis networks and their cache;
# design D6), included by src/core/src/reliability/sources.cmake.
# Owner: NETWORK. Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/build.cpp)
