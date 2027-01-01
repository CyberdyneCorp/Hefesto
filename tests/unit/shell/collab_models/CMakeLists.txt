# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# The collab view-model tests without the desktop build
# (HEFESTO_BUILD_DESKTOP=OFF), linked to the Vulkan-free
# hefesto_shell_collab_models. A desktop build runs the same files in
# hefesto_shell_tests.
# Owner: SHELL (openspec/changes/m10-diff-collab tasks 11.2, 11.4-11.7).

set(_tests "${CMAKE_CURRENT_SOURCE_DIR}/..")
hefesto_add_unit_test(hefesto_shell_collab_tests
  SOURCES
    ${_tests}/collab_compare_model_test.cpp
    ${_tests}/collab_resolver_model_test.cpp
  LIBS
    hefesto::shell_collab_models)
target_compile_definitions(hefesto_shell_collab_tests PRIVATE HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(hefesto_shell_collab_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit/collab")
