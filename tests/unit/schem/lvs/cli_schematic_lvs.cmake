# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto-cli runs schematic-driven LVS end to end on sky130
# (capability schematic-simulation-integration "Schematic-driven LVS
# command", "Schematic to layout cross-probing"; M9 R9 task 16.3): the
# layout sky130_fd_sc_hd__inv_1 of the pinned sky130A set is extracted,
# SCHEM-LVS-01's Hefesto-drawn inv_1.sch is compared with it by `schematic
# lvs` with the PDK's netgen setup file, and the run must match (comp.out
# "match uniquely"); the gate port A cross-probes to a layout place. The
# broken variant makes the schematic's nfet a low-Vt device: the run must
# report a mismatch (exit status 1; comp.out has no unique match) while A
# still cross-probes. Prints SKIPPED when the sky130 or sky130-xschem set is
# not in .cache/pdks.
# Owner: SCHEM (M9 R9).
#
#   cmake -DCLI=<hefesto-cli> -DPDK=<.../sky130A> -DXSCHEM=<.../xschem sky130A> -DCASE=<SCHEM-LVS-01 input>
#         -DWORK=<folder> -DBROKEN=0|1 -P cli_schematic_lvs.cmake

set(tech "${PDK}/libs.tech/magic/sky130A.tech")
set(mag "${PDK}/libs.ref/sky130_fd_sc_hd/mag")
set(setup "${XSCHEM}/libs.tech/netgen/sky130A_setup.tcl")
if(NOT EXISTS "${tech}" OR NOT IS_DIRECTORY "${mag}" OR NOT EXISTS "${setup}")
  message("SKIPPED: the sky130A and sky130-xschem PDK sets are not in .cache/pdks")
  return()
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/pdk")
# PDK_ROOT for `schematic pdk sky130A` (a copy: the sandbox does not follow links out of the root).
file(COPY "${XSCHEM}" DESTINATION "${WORK}/pdk")
file(READ "${CASE}/inv_1.sch" schematic)
if(BROKEN)
  # The pull-down transistor becomes a low-Vt device: a device class the layout does not have.
  string(REPLACE "model=nfet_01v8 " "model=nfet_01v8_lvt " schematic "${schematic}")
endif()
file(WRITE "${WORK}/inv_1.sch" "${schematic}")
set(cell sky130_fd_sc_hd__inv_1)
string(CONCAT script
    "schematic pdk sky130A; schematic open inv_1.sch; "
    "tech load ${tech} -noprompt; addpath ${mag}; load ${cell}; extract path .; "
    "schematic lvs -layout ${cell} ${setup} comp.out; "
    "puts \"probe A: [schematic lvs -tolayout A]\"; quit")
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E env "PDK_ROOT=${WORK}/pdk" "${CLI}" --no-log -c "${script}"
  WORKING_DIRECTORY "${WORK}"
  RESULT_VARIABLE status
  OUTPUT_VARIABLE out
  ERROR_VARIABLE err)
# The headless exit status of the last run ("Headless LVS"): 0 match, 1 mismatch.
set(expected 0)
if(BROKEN)
  set(expected 1)
endif()
if(NOT status EQUAL expected)
  message(FATAL_ERROR "hefesto-cli exited ${status}, expected ${expected}\nstdout:\n${out}\nstderr:\n${err}")
endif()
if(NOT EXISTS "${WORK}/comp.out")
  message(FATAL_ERROR "comp.out was not written\nstdout:\n${out}\nstderr:\n${err}")
endif()
file(READ "${WORK}/comp.out" log)
string(FIND "${log}" "Final result: Circuits match uniquely." matched)
if(BROKEN AND NOT matched EQUAL -1)
  message(FATAL_ERROR "the broken schematic matched:\n${log}")
elseif(NOT BROKEN AND matched EQUAL -1)
  message(FATAL_ERROR "comp.out reports no unique match:\n${log}\nstdout:\n${out}\nstderr:\n${err}")
endif()
# The gate port A is matched in both variants: its layout place (use path, x, y, type).
string(REGEX MATCH "probe A: {{} -?[0-9]+ -?[0-9]+ [^}\n]+}" probed "${out}${err}")
if(probed STREQUAL "")
  message(FATAL_ERROR "schematic lvs -tolayout A gave no layout place\nstdout:\n${out}\nstderr:\n${err}")
endif()
