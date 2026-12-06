# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hello-c: builds with the installed SDK alone or inside the Hefesto build (plugins/samples).
cmake_minimum_required(VERSION 3.21)
project(hefesto_sample_hello_c LANGUAGES C)

if(NOT COMMAND hefesto_add_plugin)
  find_package(HefestoPluginSDK 1.0 REQUIRED)
endif()
if(PROJECT_IS_TOP_LEVEL)
  enable_testing()  # the <target>_check_exports test of hefesto_add_plugin
endif()

hefesto_add_plugin(plugin_sample_hello_c OUTPUT_NAME hello MANIFEST plugin.json SOURCES hello.c)
