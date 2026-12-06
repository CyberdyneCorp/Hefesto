# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# `hefesto-cli --signoff` and the POSIX tool runner (CMD, HOSTS). Built
# only where the CLI library is (POSIX hosts).
if(TARGET hefesto_cli_lib)
  hefesto_add_unit_test(hefesto_signoff_cli_tests SOURCES signoff_cli_test.cpp LIBS hefesto_cli_lib)
  target_compile_definitions(hefesto_signoff_cli_tests PRIVATE HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
endif()
