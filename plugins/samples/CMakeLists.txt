# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# The SDK sample plugins (capability plugin-sdk, Requirement "Sample plugins"; openspec/changes/m13-plugins
# design D6, tasks 10.1-10.3), built inside the Hefesto build when HEFESTO_BUILD_PLUGIN_SAMPLES is ON, through
# the same CMake package an SDK user gets (the build-tree HefestoPluginSDKConfig.cmake). Each sample also
# builds alone against an installed SDK (tests/sdk/out_of_tree). Owner: SAMPLES.
#
# Staging: ${HEFESTO_PLUGIN_SAMPLES_ROOT}/<id>/<version>/ (installed form; one root for the three samples).
#   plugin_sample_hello_c       libhello      org.hefesto.samples.hello-c      prefix hello
#   plugin_sample_hello_cpp     libhellocpp   org.hefesto.samples.hello-cpp    prefix hellocpp
#   plugin_sample_rect_csv_io   librectcsv    org.hefesto.samples.rect-csv-io  prefix example

if(NOT COMMAND hefesto_add_plugin)
  find_package(HefestoPluginSDK 1.0 REQUIRED CONFIG PATHS "${HEFESTO_PLUGIN_SDK_BUILD_CONFIG_DIR}" NO_DEFAULT_PATH)
endif()

set(HEFESTO_PLUGIN_SAMPLES_ROOT "${CMAKE_BINARY_DIR}/plugins/samples" CACHE INTERNAL "Plugin root of the SDK samples")
set(HEFESTO_PLUGIN_STAGING_DIR "${HEFESTO_PLUGIN_SAMPLES_ROOT}")

add_subdirectory(hello-c)
add_subdirectory(hello-cpp)
add_subdirectory(rect-csv-io)
add_subdirectory(posted-mutation)  # m13-plugins task 10.7 (RUNTIME, round 2)

foreach(_sample IN ITEMS plugin_sample_hello_c plugin_sample_hello_cpp plugin_sample_rect_csv_io)
  if(COMMAND hefesto_set_warnings)
    hefesto_set_warnings(${_sample})
  endif()
  target_compile_options(${_sample} PRIVATE $<$<COMPILE_LANGUAGE:C>:-Wall -Wextra -Wpedantic>
                                            $<$<AND:$<COMPILE_LANGUAGE:C>,$<BOOL:${HEFESTO_WARNINGS_AS_ERRORS}>>:-Werror>)
endforeach()

# Static built-in variants (Q-PLUGIN-26): LOADER's plugin_builtin_test_host links these (PLUGIN-PLAT-04/-05).
foreach(_row IN ITEMS "hello_c|hello|hello-c/hello.c" "hello_cpp|hellocpp|hello-cpp/hello.cpp"
                      "rect_csv_io|example|rect-csv-io/src/rect_csv_io.cpp")
  string(REPLACE "|" ";" _row "${_row}")
  list(GET _row 0 _name)
  list(GET _row 1 _prefix)
  list(GET _row 2 _source)
  add_library(plugin_sample_${_name}_builtin STATIC ${_source})
  target_link_libraries(plugin_sample_${_name}_builtin PUBLIC Hefesto::PluginSDK)
  target_compile_definitions(plugin_sample_${_name}_builtin PRIVATE HF_BUILTIN_PREFIX=${_prefix})
  set_target_properties(plugin_sample_${_name}_builtin PROPERTIES C_STANDARD 11 CXX_VISIBILITY_PRESET hidden
                                                                  C_VISIBILITY_PRESET hidden)
endforeach()

# Harness-free CTests through hefesto-cli (PLUGIN-ABI-01's result part): they need LOADER's --plugin-path,
# --developer-mode and --yes-permissions; registered only when hefesto-cli is built.
if(TARGET hefesto-cli)
  add_test(NAME plugin.sample.hello-c
           COMMAND hefesto-cli --no-log --developer-mode --plugin-path "${HEFESTO_PLUGIN_SAMPLES_ROOT}"
                   --plugin org.hefesto.samples.hello-c -c "puts [hello::greet -name ada]")
  add_test(NAME plugin.sample.hello-cpp
           COMMAND hefesto-cli --no-log --developer-mode --plugin-path "${HEFESTO_PLUGIN_SAMPLES_ROOT}"
                   --plugin org.hefesto.samples.hello-cpp -c "puts [hellocpp::greet -name ada]")
  set_tests_properties(plugin.sample.hello-c plugin.sample.hello-cpp PROPERTIES
    LABELS "plugin-sdk" PASS_REGULAR_EXPRESSION "(^|\n)hi ada(\n|$)")
endif()
