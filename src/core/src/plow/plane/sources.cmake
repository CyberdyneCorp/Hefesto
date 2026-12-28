# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of plow/plane (openspec/changes/m12-plowing design D3). Owner: PLANE.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/frame.cpp
  ${CMAKE_CURRENT_LIST_DIR}/working_planes.cpp)
