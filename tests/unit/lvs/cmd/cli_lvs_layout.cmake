# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto-cli runs `lvs -layout` on sky130_fd_sc_hd__inv_1 from the pinned
# sky130A data set (capability lvs-command "Layout netlist from
# extraction", "Headless LVS"; M9 R5 task 12.2). The schematic side is the
# cell's own `ext2spice lvs` netlist written first in the same session, so
# the run must match (exit status 0), and the user's `ext2spice` settings
# set afterwards (`format hspice`) must be left unchanged by `lvs -layout`.
# The `.ext` files go to the work folder (`extract path .`), never into the
# PDK. Prints SKIPPED when the PDK set is not in .cache/pdks. Owner: LVSCMD
# (written by MAPS, M9 R5).
#
#   cmake -DCLI=<hefesto-cli> -DPDK=<.../sky130A> -DWORK=<folder> -P cli_lvs_layout.cmake

set(tech "${PDK}/libs.tech/magic/sky130A.tech")
set(mag "${PDK}/libs.ref/sky130_fd_sc_hd/mag")
if(NOT EXISTS "${tech}" OR NOT IS_DIRECTORY "${mag}")
  message("SKIPPED: the sky130A PDK set is not in .cache/pdks")
  return()
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
set(cell sky130_fd_sc_hd__inv_1)
string(CONCAT script
    "tech load ${tech} -noprompt; addpath ${mag}; load ${cell}; extract path .; extract all; "
    "ext2spice lvs; ext2spice -o schematic.spice ${cell}; ext2spice default; ext2spice format hspice; "
    "lvs -layout ${cell} schematic.spice nosetup comp.out; "
    "puts \"format after lvs: [ext2spice format]\"; quit")
execute_process(
  COMMAND "${CLI}" --no-log -c "${script}"
  WORKING_DIRECTORY "${WORK}"
  RESULT_VARIABLE status
  OUTPUT_VARIABLE out
  ERROR_VARIABLE err)
if(NOT status EQUAL 0)
  message(FATAL_ERROR "hefesto-cli exited ${status}, expected 0\nstdout:\n${out}\nstderr:\n${err}")
endif()
foreach(name schematic.spice comp.out ${cell}.ext)
  if(NOT EXISTS "${WORK}/${name}")
    message(FATAL_ERROR "${name} was not written\nstdout:\n${out}\nstderr:\n${err}")
  endif()
endforeach()
file(READ "${WORK}/comp.out" log)
string(FIND "${log}" "match uniquely." matched)
if(matched EQUAL -1)
  message(FATAL_ERROR "comp.out reports no unique match:\n${log}")
endif()
string(FIND "${out}${err}" "format after lvs: HSPICE" kept)
string(FIND "${out}${err}" "format after lvs: hspice" kept_lower)
if(kept EQUAL -1 AND kept_lower EQUAL -1)
  message(FATAL_ERROR "ext2spice format changed by lvs -layout\nstdout:\n${out}\nstderr:\n${err}")
endif()
