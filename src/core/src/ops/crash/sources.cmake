# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of ops/crash (raw record, report builder, store), included by
# ops/sources.cmake. The report's commit and build type are fixed at
# configure time (the release job configures from a clean checkout).
#
# Owner: CRASH.

find_package(Git QUIET)
set(_ops_commit "unknown")
if(GIT_FOUND)
  execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=12 HEAD
                  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                  OUTPUT_VARIABLE _ops_git_commit OUTPUT_STRIP_TRAILING_WHITESPACE
                  RESULT_VARIABLE _ops_git_result ERROR_QUIET)
  if(_ops_git_result EQUAL 0 AND _ops_git_commit MATCHES "^[0-9a-f]+$")
    set(_ops_commit "${_ops_git_commit}")
  endif()
endif()
set(_ops_build_type "${CMAKE_BUILD_TYPE}")
if(NOT _ops_build_type MATCHES "^[A-Za-z]+$")
  set(_ops_build_type "unknown")
endif()

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/raw_record.cpp
  ${CMAKE_CURRENT_LIST_DIR}/report.cpp
  ${CMAKE_CURRENT_LIST_DIR}/store.cpp
  ${CMAKE_CURRENT_LIST_DIR}/utc.cpp)
set_property(SOURCE "${CMAKE_CURRENT_LIST_DIR}/report.cpp" APPEND PROPERTY COMPILE_DEFINITIONS
             "HEFESTO_OPS_COMMIT=\"${_ops_commit}\"" "HEFESTO_OPS_BUILD_TYPE=\"${_ops_build_type}\"")
