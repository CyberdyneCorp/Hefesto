# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Plugins in hefesto-cli (m13-plugins tasks 6.5-6.7): hefesto_plugin_cli_tests
# links hefesto_cli_lib, so its sources are named *_tests.cpp (outside the
# plugin area's *_test.cpp glob, which links the core only). Two small
# libraries back PLUGIN-SEC-06: libgeom (a shared library whose install name
# / soname is resolved through the plugin's own folder) and the plugin that
# needs it, linked with a run path of the library's own directory only.
# Owner: LOADER.

# PLUGIN-PLAT-04 (task 6.8, Q-PLUGIN-26): a host with hello-c and hello-cpp
# compiled in as built-ins through the generated static table.
# plugins/samples (and HEFESTO_BUILD_PLUGIN_SAMPLES) come after tests/unit
# in the top-level CMakeLists.txt, so the host is defined at the end of the
# top-level configure.
set(HEFESTO_PLUGIN_CLI_TEST_DIR "${CMAKE_CURRENT_SOURCE_DIR}" CACHE INTERNAL "tests/unit/plugin/cli")
function(_hefesto_plugin_builtin_test_host)
  if(NOT TARGET plugin_sample_hello_c_builtin OR NOT TARGET plugin_sample_hello_cpp_builtin)
    return()
  endif()
  include("${PROJECT_SOURCE_DIR}/src/core/src/plugin/loader/builtin_table.cmake")
  hefesto_add_unit_test(plugin_builtin_test_host SOURCES "${HEFESTO_PLUGIN_CLI_TEST_DIR}/builtin_host_tests.cpp"
                        LIBS hefesto::core)
  hefesto_builtin_plugin_table(plugin_builtin_test_host PLUGINS hello-c hello-cpp)
  target_include_directories(plugin_builtin_test_host PRIVATE "${HEFESTO_PLUGIN_CLI_TEST_DIR}/..")
endfunction()
cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL _hefesto_plugin_builtin_test_host)

# Round-1 integration (task 28.1): the fixture plugins' built-in variants
# loaded by a plugin::Runtime attached to a real dispatcher and editor.
function(_hefesto_plugin_fixture_test_host)
  set(_fixtures viafix undeclared many_commands foreign_build_id)
  foreach(_f IN LISTS _fixtures)
    if(NOT TARGET plugin_fixture_${_f}_builtin)
      return()
    endif()
  endforeach()
  list(TRANSFORM _fixtures PREPEND plugin_fixture_)
  list(TRANSFORM _fixtures APPEND _builtin)
  hefesto_add_unit_test(plugin_fixture_test_host SOURCES "${HEFESTO_PLUGIN_CLI_TEST_DIR}/fixture_host_tests.cpp"
                        LIBS hefesto::core ${_fixtures})
  target_include_directories(plugin_fixture_test_host PRIVATE "${HEFESTO_PLUGIN_CLI_TEST_DIR}/.."
                                                              "${PROJECT_SOURCE_DIR}/tests/unit/common")
  target_compile_definitions(plugin_fixture_test_host PRIVATE
    HEFESTO_PLUGIN_FIXTURE_SOURCE_DIR="${HEFESTO_PLUGIN_CLI_TEST_DIR}/../fixtures")
endfunction()
cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL _hefesto_plugin_fixture_test_host)

# Round 2 (RUNTIME, tasks 3.5, 10.7, 12.1-12.3): the fault counter, the long-callback timer, post_command,
# tasks and the deprecation path through a Runtime, with fixtures and the posted-mutation sample as built-ins.
function(_hefesto_plugin_runtime_test_host)
  set(_libs plugin_fixture_bad_status_builtin plugin_fixture_slow_builtin plugin_fixture_deprecated_caller_builtin
            plugin_sample_posted_mutation_builtin)
  foreach(_l IN LISTS _libs)
    if(NOT TARGET ${_l})
      return()
    endif()
  endforeach()
  hefesto_add_unit_test(plugin_runtime_test_host SOURCES "${HEFESTO_PLUGIN_CLI_TEST_DIR}/runtime_host_tests.cpp"
                        LIBS hefesto::core ${_libs})
  target_include_directories(plugin_runtime_test_host PRIVATE "${HEFESTO_PLUGIN_CLI_TEST_DIR}/.."
                                                              "${PROJECT_SOURCE_DIR}/tests/unit/common")
  target_compile_definitions(plugin_runtime_test_host PRIVATE
    HEFESTO_PLUGIN_FIXTURE_SOURCE_DIR="${HEFESTO_PLUGIN_CLI_TEST_DIR}/../fixtures"
    HEFESTO_PLUGIN_SAMPLES_SOURCE_DIR="${PROJECT_SOURCE_DIR}/plugins/samples")
endfunction()
cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL _hefesto_plugin_runtime_test_host)

if(NOT TARGET hefesto_cli_lib)
  return()
endif()

add_library(plugin_sec06_geom SHARED sec06/geom.c)
set_target_properties(plugin_sec06_geom PROPERTIES OUTPUT_NAME geom C_VISIBILITY_PRESET default)
if(APPLE)
  set_target_properties(plugin_sec06_geom PROPERTIES INSTALL_NAME_DIR "@rpath" BUILD_WITH_INSTALL_NAME_DIR ON)
endif()

add_library(plugin_sec06_plugin MODULE sec06/plugin.c)
target_link_libraries(plugin_sec06_plugin PRIVATE plugin_sec06_geom)
if(APPLE)
  set(_origin "@loader_path")
else()
  set(_origin "$ORIGIN")
endif()
set_target_properties(plugin_sec06_plugin PROPERTIES
  BUILD_WITH_INSTALL_RPATH ON
  INSTALL_RPATH "${_origin}"
  SKIP_BUILD_RPATH OFF)

hefesto_add_unit_test(hefesto_plugin_cli_tests SOURCES plugin_cli_tests.cpp crash_attribution_tests.cpp
                      LIBS hefesto_cli_lib)
add_dependencies(hefesto_plugin_cli_tests plugin_sec06_plugin plugin_sec06_geom)
target_include_directories(hefesto_plugin_cli_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_definitions(hefesto_plugin_cli_tests PRIVATE
  HEFESTO_SEC06_PLUGIN="$<TARGET_FILE:plugin_sec06_plugin>"
  HEFESTO_SEC06_GEOM="$<TARGET_FILE:plugin_sec06_geom>")

# PLUGIN-FLT-01 (task 12.4): a child hefesto-cli crashes inside the crash fixture; the next run reports it.
if(TARGET plugin_fixture_crash AND TARGET hefesto-cli)
  add_dependencies(hefesto_plugin_cli_tests hefesto-cli plugin_fixture_crash)
  target_compile_definitions(hefesto_plugin_cli_tests PRIVATE
    HEFESTO_CLI_EXE="$<TARGET_FILE:hefesto-cli>"
    HEFESTO_CRASH_FIXTURE_ROOT="${HEFESTO_PLUGIN_FIXTURE_ROOT}/crash")
endif()
