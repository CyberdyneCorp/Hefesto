# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Tests of the plugin SDK (openspec/changes/m13-plugins tasks 4.1-4.4, 10.1-10.3; owner SDK):
#   hefesto_plugin_sdk_tests            Catch2: the C++20 wrapper, hello-c, hello-cpp and rect-csv-io through
#                                       the in-process fake host (fake_host.hpp), linked as static built-ins
#   plugin.sdk.header_matrix.<cc>       PLUGIN-SDK-02: plugin.h as C11 and C++20, plugin.hpp with exceptions,
#                                       without exceptions and without RTTI, -Wall -Wextra -pedantic -Werror,
#                                       once per compiler found on the runner
#   plugin.sdk.no_wrapper_exports       task 4.1: a default-visibility library including plugin.hpp exports
#                                       no hf:: symbol
#   plugin.sdk.out_of_tree              PLUGIN-SDK-01: hello-cpp built from the installed SDK alone
# The samples' and fixtures' own <target>_check_exports tests come from hefesto_add_plugin.

if(NOT TARGET hefesto_plugin_abi)
  return()
endif()
get_target_property(_sdk_includes hefesto_plugin_abi INTERFACE_INCLUDE_DIRECTORIES)
string(REGEX REPLACE "\\$<BUILD_INTERFACE:([^>]*)>" "\\1" _sdk_includes "${_sdk_includes}")

# ---- unit tests through the fake host --------------------------------------------------------------------
if(COMMAND hefesto_add_unit_test AND TARGET plugin_sample_hello_c_builtin AND TARGET plugin_fixture_throwing_builtin)
  hefesto_add_unit_test(hefesto_plugin_sdk_tests SOURCES wrapper_test.cpp rect_csv_test.cpp
    LIBS hefesto::plugin_abi plugin_fixture_throwing_builtin plugin_sample_hello_c_builtin
         plugin_sample_hello_cpp_builtin plugin_sample_rect_csv_io_builtin)
  target_include_directories(hefesto_plugin_sdk_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
endif()

# ---- PLUGIN-SDK-02: the header compile matrix ------------------------------------------------------------
set(_compilers "default|${CMAKE_C_COMPILER}|${CMAKE_CXX_COMPILER}")
foreach(_pair IN ITEMS "gcc|gcc|g++" "clang|clang|clang++")
  string(REPLACE "|" ";" _pair "${_pair}")
  list(GET _pair 0 _label)
  list(GET _pair 1 _cc_name)
  list(GET _pair 2 _cxx_name)
  find_program(_cc_${_label} NAMES ${_cc_name}-14 ${_cc_name}-13 ${_cc_name})
  find_program(_cxx_${_label} NAMES ${_cxx_name}-14 ${_cxx_name}-13 ${_cxx_name})
  if(_cc_${_label} AND _cxx_${_label})
    list(APPEND _compilers "${_label}|${_cc_${_label}}|${_cxx_${_label}}")
  endif()
endforeach()
foreach(_row IN LISTS _compilers)
  string(REPLACE "|" ";" _row "${_row}")
  list(GET _row 0 _label)
  list(GET _row 1 _cc)
  list(GET _row 2 _cxx)
  add_test(NAME plugin.sdk.header_matrix.${_label}
           COMMAND "${CMAKE_COMMAND}" -DCC=${_cc} -DCXX=${_cxx} "-DINCLUDES=${_sdk_includes}"
                   -DSOURCES=${CMAKE_CURRENT_SOURCE_DIR}/header_matrix -DSYSROOT=${CMAKE_OSX_SYSROOT}
                   -DOUT=${CMAKE_CURRENT_BINARY_DIR}/header_matrix/${_label}
                   -P "${CMAKE_CURRENT_SOURCE_DIR}/header_matrix.cmake")
  set_tests_properties(plugin.sdk.header_matrix.${_label} PROPERTIES LABELS "plugin-sdk"
                       SKIP_REGULAR_EXPRESSION "SKIP-TOOLCHAIN")
endforeach()

# ---- task 4.1: no wrapper symbol exported ----------------------------------------------------------------
add_library(plugin_sdk_default_visibility MODULE header_matrix/plugin_hpp.cpp)
target_link_libraries(plugin_sdk_default_visibility PRIVATE hefesto::plugin_abi)
hefesto_set_warnings(plugin_sdk_default_visibility)
add_test(NAME plugin.sdk.no_wrapper_exports
         COMMAND "${CMAKE_COMMAND}" -DLIBRARY=$<TARGET_FILE:plugin_sdk_default_visibility> -DNM=${CMAKE_NM}
                 -DAPPLE=${APPLE} -P "${CMAKE_CURRENT_SOURCE_DIR}/check_no_wrapper_exports.cmake")
set_tests_properties(plugin.sdk.no_wrapper_exports PROPERTIES LABELS "plugin-sdk")

# ---- PLUGIN-SDK-01: out-of-tree build against the installed SDK ------------------------------------------
add_test(NAME plugin.sdk.out_of_tree
         COMMAND "${CMAKE_COMMAND}" -DBUILD_DIR=${CMAKE_BINARY_DIR} -DWORK=${CMAKE_CURRENT_BINARY_DIR}/out_of_tree
                 "-DGENERATOR=${CMAKE_GENERATOR}" -DCXX=${CMAKE_CXX_COMPILER} -DCC=${CMAKE_C_COMPILER}
                 -DSYSROOT=${CMAKE_OSX_SYSROOT} -DCONFIG=$<CONFIG>
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/out_of_tree/run.cmake")
set_tests_properties(plugin.sdk.out_of_tree PROPERTIES LABELS "plugin-sdk" TIMEOUT 600 RUN_SERIAL TRUE)
