# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto_shell_collab_models: the view models of the visual diff, the
# conflict resolver and the change-on-disk prompt, built without Raven and
# without Vulkan for builds with HEFESTO_BUILD_DESKTOP=OFF, so their tests
# (tests/unit/shell/collab_models) run on any machine. A desktop build
# compiles the same sources into hefesto_shell_desktop instead
# (../CMakeLists.txt), so this target is never linked next to it.
# Owner: SHELL (openspec/changes/m10-diff-collab tasks 11.2, 11.4-11.7).

set(_shell "${CMAKE_CURRENT_SOURCE_DIR}/..")
add_library(hefesto_shell_collab_models STATIC
  ${_shell}/src/collab_compare_model.cpp
  ${_shell}/src/collab_resolver_model.cpp)
add_library(hefesto::shell_collab_models ALIAS hefesto_shell_collab_models)
target_include_directories(hefesto_shell_collab_models PUBLIC "$<BUILD_INTERFACE:${_shell}/include>")
target_link_libraries(hefesto_shell_collab_models PUBLIC hefesto::core)
hefesto_set_warnings(hefesto_shell_collab_models)
