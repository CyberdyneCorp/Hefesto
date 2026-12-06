# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto-cli --netgen (capability lvs-command "netgen command namespace",
# M9 R9): a netgen-style script whose `lvs` mismatches and which ends with
# `exit 0`. The run must exit 0, print the console banner of the mode first
# (netgen-compat ON: netgen's banner and its two `Warning: netgen command`
# lines; OFF: Hefesto's one line), echo no command result, and print nothing
# after `exit`. Owner: LVSCMD.
#
#   cmake -DCLI=<hefesto-cli> -DDATA=<tests/data/lvs/cmd> -DWORK=<folder> -DCOMPAT=ON|OFF
#         -P cli_lvs_netgen.cmake

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${DATA}/layout.spice" "${DATA}/mismatch.spice" DESTINATION "${WORK}")
file(WRITE "${WORK}/run.tcl"
  "set code [catch {lvs layout.spice mismatch.spice nosetup comp.out} result]\n"
  "puts \"(1) code $code\"\n"
  "set code [catch {reset} result]\n"
  "puts \"(2) code $code: $result\"\n"
  "set value result_echo_marker\n"
  "exit 0\n"
  "puts \"after exit\"\n")
if(COMPAT STREQUAL "ON")
  set(setting "netgen-compat=on")
else()
  set(setting "netgen-compat=off")
endif()
execute_process(
  COMMAND "${CLI}" --netgen --no-log --setting "${setting}" run.tcl
  WORKING_DIRECTORY "${WORK}"
  RESULT_VARIABLE status
  OUTPUT_VARIABLE out
  ERROR_VARIABLE err)
if(NOT status EQUAL 0)
  message(FATAL_ERROR "hefesto-cli --netgen exited ${status}, expected 0\nstdout:\n${out}\nstderr:\n${err}")
endif()
if(COMPAT STREQUAL "ON")
  set(banner "^Netgen 1\\.5\\.327 compiled on [^\n]*\nWarning: netgen command 'format' use fully-qualified name '::netgen::format'\nWarning: netgen command 'global' use fully-qualified name '::netgen::global'\n")
else()
  set(banner "^Hefesto [^\n]* LVS console \\(netgen 1\\.5\\.327 commands\\)\n")
endif()
if(NOT out MATCHES "${banner}")
  message(FATAL_ERROR "the console banner (netgen-compat ${COMPAT}) is missing\nstdout:\n${out}")
endif()
foreach(text "(1) code 0" "LVS Done.")
  string(FIND "${out}" "${text}" found)
  if(found EQUAL -1)
    message(FATAL_ERROR "'${text}' is missing\nstdout:\n${out}\nstderr:\n${err}")
  endif()
endforeach()
# A word that no banner date or console text holds (the banner's time, such
# as 00:42:25, once contained the former marker 42).
foreach(text "after exit" "result_echo_marker")
  string(FIND "${out}${err}" "${text}" found)
  if(NOT found EQUAL -1)
    message(FATAL_ERROR "'${text}' was printed\nstdout:\n${out}\nstderr:\n${err}")
  endif()
endforeach()
# M9 R10 (proposed row R10-LVS-5): netgen's shell has no `reset`; with
# netgen-compat ON the console leaves Magic's out (NG-HIER-04), OFF keeps it.
if(COMPAT STREQUAL "ON")
  set(reset_line "(2) code 1: invalid command name \"reset\"")
else()
  set(reset_line "(2) code 0:")
endif()
string(FIND "${out}" "${reset_line}" found)
if(found EQUAL -1)
  message(FATAL_ERROR "'${reset_line}' is missing (netgen-compat ${COMPAT})\nstdout:\n${out}\nstderr:\n${err}")
endif()
if(NOT EXISTS "${WORK}/comp.out")
  message(FATAL_ERROR "comp.out was not written")
endif()
