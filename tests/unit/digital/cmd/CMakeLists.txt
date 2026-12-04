# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of digital/cmd. Owner: SCAFFOLD, CLI (core workstream). Every
# *_test.cpp here is compiled into hefesto_digital_cmd_tests; when the CLI
# library is built, the --block-import option parsing is tested too.

hefesto_digital_add_tests(cmd)

if(TARGET hefesto_digital_cmd_tests AND TARGET hefesto_cli_lib)
  target_link_libraries(hefesto_digital_cmd_tests PRIVATE hefesto_cli_lib)
  target_compile_definitions(hefesto_digital_cmd_tests PRIVATE HEFESTO_DIGITAL_HAS_CLI=1)
  target_include_directories(hefesto_digital_cmd_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
endif()
