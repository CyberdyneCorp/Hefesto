# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# rect-csv-io: builds with the installed SDK alone or inside the Hefesto build (plugins/samples).
cmake_minimum_required(VERSION 3.21)
project(hefesto_sample_rect_csv_io LANGUAGES CXX)

if(NOT COMMAND hefesto_add_plugin)
  find_package(HefestoPluginSDK 1.0 REQUIRED)
endif()
if(PROJECT_IS_TOP_LEVEL)
  enable_testing()  # the <target>_check_exports test of hefesto_add_plugin
endif()

hefesto_add_plugin(plugin_sample_rect_csv_io OUTPUT_NAME rectcsv MANIFEST plugin.json
                   SOURCES src/rect_csv_io.cpp src/rect_csv.hpp)
