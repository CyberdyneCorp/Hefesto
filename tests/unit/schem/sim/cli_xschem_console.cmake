# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto-cli prints the `xschem` command's console lines (capability
# schematic-simulation-integration "Results interchange with xschem"; rows
# R7-GOLDEN-1..3, xschem-compat ON, the CLI default) also when no
# `schematic` command ran before (M9 R13 regression, SCHEM-SIM-08: the
# session's script channel was set by `schematic` only, so a script of
# `xschem raw_read` calls printed nothing on stderr).
# Owner: SCHEMSIM (M9 R13).
#
#   cmake -DCLI=<hefesto-cli> -DWORK=<folder> -P cli_xschem_console.cmake

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
execute_process(
  COMMAND "${CLI}" --no-log -c "puts \"read [xschem raw_read missing.raw]\"; quit"
  WORKING_DIRECTORY "${WORK}"
  RESULT_VARIABLE status
  OUTPUT_VARIABLE out
  ERROR_VARIABLE err)
if(NOT status EQUAL 0)
  message(FATAL_ERROR "hefesto-cli exited with ${status}:\n${out}\n${err}")
endif()
if(NOT out MATCHES "read 0")
  message(FATAL_ERROR "xschem raw_read of a missing file did not return 0:\n${out}")
endif()
if(NOT err MATCHES "raw_read\\(\\): failed to open file [^\n]*missing.raw for reading")
  message(FATAL_ERROR "xschem raw_read printed no console line on stderr:\n${err}")
endif()
