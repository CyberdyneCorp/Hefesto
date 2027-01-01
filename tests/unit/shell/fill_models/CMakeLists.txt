# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# The Fill & Density panel's view-model tests without the desktop build
# (HEFESTO_BUILD_DESKTOP=OFF): the test file hefesto_shell_tests runs in a
# desktop build, with the toolkit-free sources it covers.
# Owner: SHELL (openspec/changes/m13-tapeout-fill task 10.2).

set(_shell "${PROJECT_SOURCE_DIR}/src/shell/desktop/src")
hefesto_add_unit_test(hefesto_shell_fill_tests
  SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/../fill_density_model_test.cpp
    ${_shell}/fill_density_job.cpp
    ${_shell}/fill_density_model.cpp
  LIBS
    hefesto::core)
