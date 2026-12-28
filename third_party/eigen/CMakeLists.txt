# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Eigen 3.4.0, vendored unmodified (pin.json; openspec/changes/m10-reliability
# design D2, D7; D-39, Q-RELIABILITY-20). Header-only: an INTERFACE target
# that every user of Eigen links. EIGEN_MPL2_ONLY makes any non-MPL-2.0 Eigen
# header a compile error; EIGEN_DONT_PARALLELIZE keeps the solver on one
# thread (capability reliability-ir-drop, "Grid solver"). The include
# directory is SYSTEM so that Eigen's own warnings do not trip
# hefesto_set_warnings. Only reliability/solver includes Eigen.

add_library(hefesto_eigen INTERFACE)
add_library(hefesto::eigen ALIAS hefesto_eigen)
target_include_directories(hefesto_eigen SYSTEM INTERFACE "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>")
target_compile_definitions(hefesto_eigen INTERFACE EIGEN_MPL2_ONLY EIGEN_DONT_PARALLELIZE)
