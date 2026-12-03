# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of tapeout/signoff/report (openspec/changes/m13-tapeout-signoff/design.md D3).
# Owner: REPORT.

hefesto_add_area_tests(signoff_report DATA_DIR tapeout/signoff/report)

# The JUnit schema check of results.xml (task 5.2): the [junit-fixture] test
# writes the sample run's results.xml, then junit_check.py validates it.
if(TARGET hefesto_signoff_report_tests)
  # The tests parse results.json to check its key order and timing split.
  target_link_libraries(hefesto_signoff_report_tests PRIVATE nlohmann_json::nlohmann_json)
  find_package(Python3 COMPONENTS Interpreter)
  target_compile_definitions(hefesto_signoff_report_tests PRIVATE
    HEFESTO_SIGNOFF_XML_OUT="${CMAKE_CURRENT_BINARY_DIR}/junit/results.xml")
  add_test(NAME signoff_results_xml_write COMMAND hefesto_signoff_report_tests "[junit-fixture]")
  set_tests_properties(signoff_results_xml_write PROPERTIES FIXTURES_SETUP signoff_junit LABELS unit)
  if(Python3_Interpreter_FOUND)
    add_test(NAME signoff_results_xml_junit
             COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/junit_check.py"
                     "${CMAKE_CURRENT_BINARY_DIR}/junit/results.xml")
    set_tests_properties(signoff_results_xml_junit PROPERTIES FIXTURES_REQUIRED signoff_junit LABELS unit)
  endif()
endif()
