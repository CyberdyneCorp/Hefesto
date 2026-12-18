# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Adds bench/digital to a build without an option in the top-level
# CMakeLists.txt (m10-digital-flow task 15.1): configure with
#   -DCMAKE_PROJECT_Hefesto_INCLUDE=<repo>/bench/digital/enable.cmake
# CMake includes this file at the end of `project(Hefesto ...)`, before any
# target exists, so the target file (CMakeLists.txt here, which names its
# sources by absolute path) is included by a call deferred to the end of the
# top-level directory, where hefesto::core and nlohmann_json are defined
# (a deferred call cannot add a subdirectory).
# Owner: PERF.

include_guard(GLOBAL)
# EVAL expands the path now; a deferred call's own arguments would be read when it runs.
cmake_language(EVAL CODE
  "cmake_language(DEFER DIRECTORY [[${CMAKE_SOURCE_DIR}]] CALL include [[${CMAKE_CURRENT_LIST_DIR}/CMakeLists.txt]])")
