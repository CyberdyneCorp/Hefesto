# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# PLUGIN-SDK-01 (capability plugin-sdk, Requirement "SDK contents and license", scenario "CMake consumer";
# m13-plugins task 4.4): installs the SDK component into a prefix inside the build directory, then configures
# and builds the installed hello-cpp sample against that prefix alone (no Hefesto source or build tree on any
# search path, no package registry), and runs its export check.
#   cmake -DBUILD_DIR=<hefesto build> -DWORK=<dir> -DGENERATOR=<g> -DCXX=<c++> -DCC=<cc>
#         [-DSYSROOT=<sdk>] [-DCONFIG=<cfg>] -P run.cmake

set(_prefix "${WORK}/sdk-prefix")
set(_build "${WORK}/hello-cpp-build")
file(REMOVE_RECURSE "${_prefix}" "${_build}")

function(_run what)
  execute_process(COMMAND ${ARGN} RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  if(NOT _status EQUAL 0)
    message(FATAL_ERROR "${what} failed (${_status}):\n${_out}\n${_err}")
  endif()
  message(STATUS "${what}: ok")
endfunction()

set(_config_args "")
if(CONFIG)
  set(_config_args --config "${CONFIG}")
endif()
_run("install the PluginSDK component"
     "${CMAKE_COMMAND}" --install "${BUILD_DIR}" --component PluginSDK --prefix "${_prefix}" ${_config_args})

foreach(_item IN ITEMS include/hefesto/plugin.h include/hefesto/plugin.hpp include/hefesto/plugin_build_id.h
                       cmake/HefestoPluginSDKConfig.cmake cmake/HefestoPluginSDKConfigVersion.cmake
                       cmake/HefestoPluginSDKFunctions.cmake lib/pkgconfig/hefesto-plugin.pc LICENSE
                       samples/hello-c/hello.c samples/hello-cpp/hello.cpp samples/rect-csv-io/src/rect_csv_io.cpp)
  if(NOT EXISTS "${_prefix}/${_item}")
    message(FATAL_ERROR "the installed SDK lacks ${_item}")
  endif()
endforeach()

set(_toolchain -DCMAKE_CXX_COMPILER=${CXX})
if(SYSROOT)
  list(APPEND _toolchain -DCMAKE_OSX_SYSROOT=${SYSROOT})
endif()
_run("configure hello-cpp against the installed SDK only"
     "${CMAKE_COMMAND}" -S "${_prefix}/samples/hello-cpp" -B "${_build}" -G "${GENERATOR}" ${_toolchain}
     -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=${_prefix} -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF
     -DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF -DHefestoPluginSDK_DIR=${_prefix}/cmake)
_run("build hello-cpp" "${CMAKE_COMMAND}" --build "${_build}")
_run("hello-cpp export check" "${CMAKE_CTEST_COMMAND}" --test-dir "${_build}" --output-on-failure --no-tests=error)

file(GLOB_RECURSE _libs "${_build}/plugins/org.hefesto.samples.hello-cpp/1.0.0/bin/*/libhellocpp.*")
list(LENGTH _libs _count)
if(NOT _count EQUAL 1)
  message(FATAL_ERROR "expected one staged libhellocpp under ${_build}/plugins, found [${_libs}]")
endif()
if(NOT EXISTS "${_build}/plugins/org.hefesto.samples.hello-cpp/1.0.0/plugin.json")
  message(FATAL_ERROR "the staged plugin has no plugin.json")
endif()
message(STATUS "PLUGIN-SDK-01: hello-cpp built from the installed SDK alone: ${_libs}")
