# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Runs COMMAND (a list) and checks its exit status (EXPECT_STATUS) and that its standard output and error match
# EXPECT_REGEX; then runs THEN (a list), when given, which must exit 0. Used by tests/sdk/harness/tests.cmake.
# Owner: HARNESS.

execute_process(COMMAND ${COMMAND} RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
message("${out}${err}")
if(NOT status STREQUAL "${EXPECT_STATUS}")
  message(FATAL_ERROR "exit status ${status}, expected ${EXPECT_STATUS}")
endif()
string(REGEX MATCH "${EXPECT_REGEX}" found "${out}${err}")
if(NOT found)
  message(FATAL_ERROR "the output does not match: ${EXPECT_REGEX}")
endif()
if(THEN)
  execute_process(COMMAND ${THEN} RESULT_VARIABLE then_status)
  if(NOT then_status EQUAL 0)
    message(FATAL_ERROR "${THEN} failed with ${then_status}")
  endif()
endif()
