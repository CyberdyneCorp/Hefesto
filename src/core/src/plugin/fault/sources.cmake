# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# plugin/fault: the consecutive-error counter and the crash breadcrumbs
# (openspec/changes/m13-plugins design D3, D15). Owner: FAULT.
# Add this module's files here; never edit plugin/sources.cmake.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/breadcrumb.cpp
)
