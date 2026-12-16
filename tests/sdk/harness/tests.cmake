# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Tests of hefesto-plugin-test (m13-plugins tasks 16.1-16.3), included by src/sdk/harness/CMakeLists.txt at the end
# of the top-level configure:
#   hefesto_plugin_harness_tests       Catch2: options, comparisons, records, JUnit, the plugin folder
#   plugin.harness.golden_layout       plugin-sdk "Golden layout test": rect-csv-io imports three rows; the saved top
#                                      equals PLUGIN-IO-01's Magic capture; expected error and diagnostics
#   plugin.harness.first_difference    the same with a golden file that differs: exit 1, the first differing line
#   plugin.harness.result              hello-cpp: expect_result and expect_error
#   plugin.harness.control_chars       regression: --fuzz-importer from inputs holding a vertical tab or a form feed
#                                      (written with Tcl's own puts; hefesto-cli's console puts split them)
#   plugin.harness.junit               --junit over a passing and a failing file, checked against junit.xsd
#   plugin.harness.fuzz_importer       PLUGIN-IO-03 smoke: --fuzz-importer example.rect-csv for 10 s (the 10-minute
#                                      run is a CI dispatch)
#   plugin.harness.sanitize            --sanitize: runs in a sanitizer build (the linux-asan job), else exit 2
#                                      naming the missing build
# Owner: HARNESS.

set(_tests "${PROJECT_SOURCE_DIR}/tests/sdk/harness")
set(_tech "${PROJECT_SOURCE_DIR}/tools/golden/authoring/drctest.tech")
set(_work "${CMAKE_BINARY_DIR}/tests/sdk/harness")
file(MAKE_DIRECTORY "${_work}")

if(COMMAND hefesto_add_unit_test)
  hefesto_add_unit_test(hefesto_plugin_harness_tests SOURCES "${_tests}/harness_test.cpp" LIBS hefesto_plugin_test_lib)
endif()

if(NOT TARGET plugin_sample_rect_csv_io OR NOT TARGET plugin_sample_hello_cpp)
  return()
endif()
set(_rect "${HEFESTO_PLUGIN_SAMPLES_ROOT}/org.hefesto.samples.rect-csv-io/1.0.0")
set(_hello "${HEFESTO_PLUGIN_SAMPLES_ROOT}/org.hefesto.samples.hello-cpp/1.0.0")
set(_run "${_tests}/run_expect.cmake")

function(_hefesto_harness_test name status regex)
  add_test(NAME plugin.harness.${name}
           COMMAND "${CMAKE_COMMAND}" -DEXPECT_STATUS=${status} "-DEXPECT_REGEX=${regex}"
                   "-DCOMMAND=$<TARGET_FILE:hefesto-plugin-test>;${ARGN}" -P "${_run}")
  set_tests_properties(plugin.harness.${name} PROPERTIES LABELS "plugin-sdk")
endfunction()

_hefesto_harness_test(golden_layout 0 "PASS [^\n]*import.tcl \\(6 assertions"
  --plugin "${_rect}" --tech "${_tech}" --work-dir "${_work}" "${_tests}/rect_csv/import.tcl")
_hefesto_harness_test(first_difference 1
  "line 7 expect_layout_equal: layout differs from golden/top.mag at line 7: expected `rect 20 0 30 11`, got `rect 20 0 30 10`"
  --plugin "${_rect}" --tech "${_tech}" --work-dir "${_work}" "${_tests}/failing/mismatch.tcl")
_hefesto_harness_test(result 0 "PASS [^\n]*greet.tcl \\(2 assertions"
  --plugin "${_hello}" --work-dir "${_work}" "${_tests}/hello_cpp")
_hefesto_harness_test(control_chars 0 "fuzz example.rect-csv: [1-9][0-9]* runs"
  --plugin "${_rect}" --tech "${_tech}" --work-dir "${_work}" --fuzz-importer example.rect-csv --seconds 3 --seed 1
  --corpus "${_tests}/control_chars/corpus")
set_tests_properties(plugin.harness.control_chars PROPERTIES TIMEOUT 300)
_hefesto_harness_test(fuzz_importer 0 "fuzz example.rect-csv: [1-9][0-9]* runs"
  --plugin "${_rect}" --tech "${_tech}" --work-dir "${_work}" --fuzz-importer example.rect-csv --seconds 10
  --corpus "${_tests}/rect_csv/corpus")
set_tests_properties(plugin.harness.fuzz_importer PROPERTIES TIMEOUT 300)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME plugin.harness.junit
           COMMAND "${CMAKE_COMMAND}" -DEXPECT_STATUS=1 "-DEXPECT_REGEX=PASS [^\n]*import.tcl \\(6 assertions.*FAIL [^\n]*mismatch.tcl \\(2 assertions.*2 test files, 1 failed"
                   "-DCOMMAND=$<TARGET_FILE:hefesto-plugin-test>;--plugin;${_rect};--tech;${_tech};--work-dir;${_work};--junit;${_work}/junit.xml;${_tests}/rect_csv/import.tcl;${_tests}/failing/mismatch.tcl"
                   "-DTHEN=${Python3_EXECUTABLE};${_tests}/check_junit.py;${_work}/junit.xml;${_tests}/junit.xsd"
                   -P "${_run}")
  set_tests_properties(plugin.harness.junit PROPERTIES LABELS "plugin-sdk")
endif()

# --sanitize: in a sanitizer build (HEFESTO_SANITIZERS with address) it runs the tests; elsewhere there is no
# sanitizer sibling in the build tree, so it must refuse with status 2 and say how to get one.
if(HEFESTO_SANITIZERS MATCHES "address")
  _hefesto_harness_test(sanitize 0 "running under AddressSanitizer"
    --sanitize --plugin "${_rect}" --tech "${_tech}" --work-dir "${_work}" "${_tests}/rect_csv/import.tcl")
else()
  _hefesto_harness_test(sanitize 2 "not a sanitizer build"
    --sanitize --plugin "${_rect}" "${_tests}/rect_csv/import.tcl")
endif()
add_dependencies(hefesto-plugin-test plugin_sample_rect_csv_io plugin_sample_hello_cpp)
