# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of digital/place (placement transform, instance names, halo),
# included by digital/sources.cmake.
# Owner: PLACE.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/place.cpp
  ${CMAKE_CURRENT_LIST_DIR}/placement_math.cpp
  ${CMAKE_CURRENT_LIST_DIR}/halo_detail.cpp)
