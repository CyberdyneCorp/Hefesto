# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of reliability/solver (the grid solver; design D7), included by
# src/core/src/reliability/sources.cmake. Only these sources include Eigen
# (hefesto::eigen: Eigen 3.4.0, EIGEN_MPL2_ONLY, EIGEN_DONT_PARALLELIZE).
# Owner: SOLVER. Add new files here.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/system.cpp
  ${CMAKE_CURRENT_LIST_DIR}/numeric.cpp
  ${CMAKE_CURRENT_LIST_DIR}/solve.cpp)
target_link_libraries(hefesto_core PRIVATE hefesto::eigen)
