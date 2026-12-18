# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto-plugin-test, the plugin test harness (capability plugin-sdk, Requirement "Test harness";
# openspec/changes/m13-plugins design D3, tasks 16.1-16.3). A headless host built from the hefesto-cli core: it
# links hefesto_cli_lib (hefesto::cli::run, the POSIX plugin loader) and runs each test file in its own session.
# Apache-2.0 like the rest of the SDK. Owner: HARNESS.
#
# src/sdk is configured before src/core and src/cli, so the targets are defined at the end of the top-level
# configure (cmake_language DEFER), when hefesto_cli_lib, the samples and the unit-test helpers exist. The tests
# are in tests/sdk/harness/tests.cmake.

set(HEFESTO_PLUGIN_HARNESS_DIR "${CMAKE_CURRENT_SOURCE_DIR}" CACHE INTERNAL "src/sdk/harness")

function(_hefesto_plugin_harness)
  if(NOT TARGET hefesto_cli_lib)
    return()  # iPadOS and other builds without hefesto-cli
  endif()
  set(_dir "${HEFESTO_PLUGIN_HARNESS_DIR}")
  add_library(hefesto_plugin_test_lib STATIC
    "${_dir}/compare.cpp" "${_dir}/fuzz.cpp" "${_dir}/harness.cpp" "${_dir}/junit.cpp" "${_dir}/options.cpp"
    "${_dir}/plugin_dir.cpp" "${_dir}/results.cpp" "${_dir}/runner.cpp" "${_dir}/sanitize.cpp"
    "${_dir}/tcl_scripts.cpp")
  target_include_directories(hefesto_plugin_test_lib PUBLIC "${_dir}")
  target_link_libraries(hefesto_plugin_test_lib PUBLIC hefesto_cli_lib nlohmann_json::nlohmann_json)
  hefesto_set_warnings(hefesto_plugin_test_lib)

  add_executable(hefesto-plugin-test "${_dir}/main.cpp")
  target_link_libraries(hefesto-plugin-test PRIVATE hefesto_plugin_test_lib)
  hefesto_set_warnings(hefesto-plugin-test)

  if(HEFESTO_BUILD_TESTS AND HEFESTO_BUILD_PLUGIN_SAMPLES)
    include("${PROJECT_SOURCE_DIR}/tests/sdk/harness/tests.cmake")
  endif()
endfunction()
cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL _hefesto_plugin_harness)
