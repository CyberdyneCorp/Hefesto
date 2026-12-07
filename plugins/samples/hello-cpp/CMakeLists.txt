# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hello-cpp: builds with the installed SDK alone (PLUGIN-SDK-01, tests/sdk/out_of_tree) or inside the Hefesto
# build (plugins/samples, HEFESTO_BUILD_PLUGIN_SAMPLES), through the same CMake package.
cmake_minimum_required(VERSION 3.21)
project(hefesto_sample_hello_cpp LANGUAGES CXX)

if(NOT COMMAND hefesto_add_plugin)
  find_package(HefestoPluginSDK 1.0 REQUIRED)
endif()
if(PROJECT_IS_TOP_LEVEL)
  enable_testing()  # the <target>_check_exports test of hefesto_add_plugin
endif()

hefesto_add_plugin(plugin_sample_hello_cpp OUTPUT_NAME hellocpp MANIFEST plugin.json SOURCES hello.cpp)
