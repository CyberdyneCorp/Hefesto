# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of ops/consent (settings keys, consent resolution, first-launch
# state, preview), included by ops/sources.cmake.
#
# Owner: CONSENT.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/consent.cpp
  ${CMAKE_CURRENT_LIST_DIR}/keys.cpp
  ${CMAKE_CURRENT_LIST_DIR}/preview.cpp)
