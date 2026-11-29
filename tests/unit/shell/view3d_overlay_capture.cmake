# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# M10 3D overlay capture (openspec/changes/m10-3d-view task 15.1, SHELL;
# hefesto-3d-visualization "Parasitic and field overlays", "Capacitance heat
# map"): the product app opens sky130A's sky130_fd_sc_hd__inv_1, runs
# `extract all` and render3d, and turns the 3D tab's overlay dropdown to
# "Capacitance heat map" through the shell's scripted input (--input), the
# way the CI Extract-button capture clicks its button:
#   0. a first run extracts the cell (`extract all`) and must write its .ext;
#   1. a probe run prints where the dropdown is ("hefesto: view3d overlay
#      button at X Y W H") and the entries' states after its --input script;
#   2. a run clicks the dropdown and picks the entry with Down and Return;
#      the menu's first highlighted item depends on Raven, so the number of
#      Down presses is tried from 1 to 4 until the app reports the heat map
#      shown ("hefesto: view3d overlay shown Capacitance heat map, …");
#   3. failing that, a click on the menu's second row for a few row heights.
# The capture of the last run is OUT. Without the pinned sky130 set the test
# prints "view3d overlay capture skipped" (SKIP_REGULAR_EXPRESSION).
#
# Variables: APP (hefesto), PDK (.../sky130A), WORK (a scratch directory),
# OUT (the .ppm to write).

set(_tech "${PDK}/libs.tech/magic/sky130A.tech")
set(_mag "${PDK}/libs.ref/sky130_fd_sc_hd/mag/sky130_fd_sc_hd__inv_1.mag")
if(NOT EXISTS "${_tech}" OR NOT EXISTS "${_mag}")
  message("view3d overlay capture skipped: no pinned sky130 set at ${PDK}")
  return()
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${_mag}" DESTINATION "${WORK}")
# Extraction runs in a run of its own, so the .ext is on disk before the
# app that shows the overlay starts, and the 3D window is never current
# while the layout is extracted (Q-MISC-82).
set(_extract "load sky130_fd_sc_hd__inv_1; select clear; extract all")
set(_setup "load sky130_fd_sc_hd__inv_1; magic::render3d")
# _setup holds ';': it is passed as one quoted argument, never through a
# CMake list (a list would split the --run line at each ';').
set(_common -T "${_tech}" --width 1280 --height 800 --no-vsync)

function(run_app input capture out_var)
  execute_process(COMMAND "${APP}" ${_common} --run "${_setup}" --input "${input}" --capture "${capture}" --capture-frames 60
                  WORKING_DIRECTORY "${WORK}" OUTPUT_VARIABLE _out ERROR_VARIABLE _err RESULT_VARIABLE _rc
                  TIMEOUT 240)
  message("${_out}")
  if(NOT _err STREQUAL "")
    message("stderr: ${_err}")
  endif()
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "hefesto exited with ${_rc}: ${_err}")
  endif()
  set(${out_var} "${_out}" PARENT_SCOPE)
endfunction()

# Regression (round 7 review): in mask-layer mode with magic-compat ON the
# prisms were drawn about 200x above the cell, off screen, and the count
# alone passed. The app reports whether they lie on the drawn layers.
function(check_heights out)
  if(NOT out MATCHES "hefesto: view3d overlay prisms within the drawn layers' heights")
    message(FATAL_ERROR "the heat map's prisms are not within the drawn layers' heights")
  endif()
endfunction()

execute_process(COMMAND "${APP}" -T "${_tech}" --width 1280 --height 800 --no-vsync --run "${_extract}"
                        --capture "${WORK}/extract.ppm" --capture-frames 30
                WORKING_DIRECTORY "${WORK}" OUTPUT_VARIABLE _xout ERROR_VARIABLE _xerr RESULT_VARIABLE _xrc
                TIMEOUT 240)
if(NOT EXISTS "${WORK}/sky130_fd_sc_hd__inv_1.ext")
  message(FATAL_ERROR "extract all wrote no sky130_fd_sc_hd__inv_1.ext (exit ${_xrc}): ${_xout} ${_xerr}")
endif()

run_app("wait 4000" "${WORK}/probe.ppm" _probe)
if(NOT _probe MATCHES "hefesto: view3d overlay button at ([0-9]+) ([0-9]+) ([0-9]+) ([0-9]+)")
  message(FATAL_ERROR "the probe run did not report the overlay dropdown")
endif()
set(_left "${CMAKE_MATCH_1}")
math(EXPR _x "${CMAKE_MATCH_1} + ${CMAKE_MATCH_3} / 2")
math(EXPR _y "${CMAKE_MATCH_2} + ${CMAKE_MATCH_4} / 2")
math(EXPR _bottom "${CMAKE_MATCH_2} + ${CMAKE_MATCH_4}")
if(_probe MATCHES "hefesto: view3d overlay entry Capacitance heat map[^\n]*\\(disabled\\)")
  message(FATAL_ERROR "Capacitance heat map is disabled after extract all (no .ext found)")
endif()

set(_downs "")
foreach(_n RANGE 1 4)
  string(APPEND _downs "key Down; ")
  run_app("wait 4000; down ${_x},${_y}; up ${_x},${_y}; wait 600; ${_downs}key Return; wait 6000" "${OUT}" _run)
  if(_run MATCHES "hefesto: view3d overlay shown Capacitance heat map, [1-9][0-9]* prisms")
    check_heights("${_run}")
    message("view3d overlay capture: Capacitance heat map after ${_n} Down")
    return()
  endif()
endforeach()
# Without keyboard navigation in the menu: a click on its second row (the
# menu opens under the button's left edge), for a few row heights.
foreach(_row 20 24 28 32 36)
  math(EXPR _ix "${_left} + 40")
  math(EXPR _iy "${_bottom} + (${_row} * 3) / 2")
  run_app("wait 4000; down ${_x},${_y}; up ${_x},${_y}; wait 600; down ${_ix},${_iy}; up ${_ix},${_iy}; wait 6000"
          "${OUT}" _run)
  if(_run MATCHES "hefesto: view3d overlay shown Capacitance heat map, [1-9][0-9]* prisms")
    check_heights("${_run}")
    message("view3d overlay capture: Capacitance heat map after a click at row height ${_row}")
    return()
  endif()
endforeach()
message(FATAL_ERROR "the overlay dropdown did not reach Capacitance heat map")
