# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# The plugin SDK (capability plugin-sdk; openspec/changes/m13-plugins design
# D3, D5, D6). Round 1 SCAFFOLD part: the INTERFACE target
# hefesto::plugin_abi over include/ (hefesto/plugin.h) plus the generated
# hefesto/plugin_build_id.h (Q-PLUGIN-9). The core reaches the C ABI only
# through this target and never includes hefesto/plugin.hpp. The SDK
# workstream extends this file (plugin.hpp, the CMake package, pkg-config,
# install rules); everything here stays Apache-2.0 with no GPL dependency.
# Owner: SDK (created by SCAFFOLD).

include("${PROJECT_SOURCE_DIR}/cmake/plugin_build_id.cmake")

set(HEFESTO_PLUGIN_SDK_GENERATED_INCLUDE "${CMAKE_CURRENT_BINARY_DIR}/include")
hefesto_plugin_build_id("${CMAKE_CURRENT_SOURCE_DIR}/include/hefesto/plugin.h"
                        "${HEFESTO_PLUGIN_SDK_GENERATED_INCLUDE}/hefesto/plugin_build_id.h")
message(STATUS "Hefesto: plugin API build id ${HEFESTO_PLUGIN_BUILD_ID}")

add_library(hefesto_plugin_abi INTERFACE)
add_library(hefesto::plugin_abi ALIAS hefesto_plugin_abi)
target_include_directories(hefesto_plugin_abi INTERFACE
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
  "$<BUILD_INTERFACE:${HEFESTO_PLUGIN_SDK_GENERATED_INCLUDE}>")

# SDK workstream: the build-tree CMake package, pkg-config and the PluginSDK install component.
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/HefestoPluginSDKBuild.cmake")

# HARNESS (m13-plugins tasks 16.1-16.3): hefesto-plugin-test.
add_subdirectory(harness)
