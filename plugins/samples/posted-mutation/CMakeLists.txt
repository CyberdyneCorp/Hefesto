# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# posted-mutation (m13-plugins task 10.7): builds with the installed SDK alone or inside the Hefesto build
# (plugins/samples, HEFESTO_BUILD_PLUGIN_SAMPLES), through the same CMake package.
cmake_minimum_required(VERSION 3.21)
project(hefesto_sample_posted_mutation LANGUAGES CXX)

if(NOT COMMAND hefesto_add_plugin)
  find_package(HefestoPluginSDK 1.0 REQUIRED)
endif()
if(PROJECT_IS_TOP_LEVEL)
  enable_testing()  # the <target>_check_exports test of hefesto_add_plugin
endif()

hefesto_add_plugin(plugin_sample_posted_mutation OUTPUT_NAME postmut MANIFEST plugin.json
                   SOURCES src/posted_mutation.cpp)

# Inside the Hefesto build: warnings as for the other samples, the static built-in variant (Q-PLUGIN-26) that
# the in-process tests link, and the harness-free CTest through hefesto-cli (PLUGIN-THR-01).
if(NOT PROJECT_IS_TOP_LEVEL)
  if(COMMAND hefesto_set_warnings)
    hefesto_set_warnings(plugin_sample_posted_mutation)
  endif()
  add_library(plugin_sample_posted_mutation_builtin STATIC src/posted_mutation.cpp)
  target_link_libraries(plugin_sample_posted_mutation_builtin PUBLIC Hefesto::PluginSDK)
  target_compile_definitions(plugin_sample_posted_mutation_builtin PRIVATE HF_BUILTIN_PREFIX=postmut)
  set_target_properties(plugin_sample_posted_mutation_builtin PROPERTIES CXX_VISIBILITY_PRESET hidden)
  if(TARGET hefesto-cli)
    add_test(NAME plugin.sample.posted-mutation
             COMMAND hefesto-cli --no-log --developer-mode --plugin-path "${HEFESTO_PLUGIN_SAMPLES_ROOT}"
                     --plugin org.hefesto.samples.posted-mutation --yes-permissions layout.write
                     -c "box values 0 0 10 10; puts [postmut::demo -layer magnet]")  # the minimum technology
    set_tests_properties(plugin.sample.posted-mutation PROPERTIES
      LABELS "plugin-sdk" PASS_REGULAR_EXPRESSION "(^|\n)-6 0(\n|$)")
  endif()
endif()
