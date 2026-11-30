# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# M10 3D field overlay capture (openspec/changes/m10-3d-view task 15.4,
# SHELL; hefesto-3d-visualization "Parasitic and field overlays"): the
# test-only app hefesto-view3d-field-fixture (the product shell with a
# fixture FieldSource of current density, view3d_field_fixture_main.cpp)
# paints two wires on a cell of view3d_tab.tech, opens the 3D tab with
# render3d and turns the overlay dropdown to "Current density" through the
# shell's scripted input (--input), as view3d_overlay_capture.cmake does:
#   1. a probe run prints where the dropdown is and the entries' states;
#      "Current density" must be enabled (the source lists it);
#   2. a run clicks the dropdown and picks the entry with Down and Return,
#      trying 1 to 6 Down presses until the app reports the overlay shown
#      with prisms and its legend in mA/µm (the product unit);
#   3. failing that, a click on the menu's fifth row for a few row heights.
# The capture of the last run is OUT.
#
# Variables: APP (hefesto-view3d-field-fixture), TECH (view3d_tab.tech),
# WORK (a scratch directory), OUT (the .ppm to write).

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
# _setup holds ';': it is passed as one quoted argument, never through a
# CMake list (a list would split the --run line at each ';').
set(_setup "load view3d_tab; box 0 0 120 30; paint ndiff; box 50 -20 70 60; paint poly; box 10 10 110 20; paint metal1; box 90 -10 105 50; paint metal2; box -10 -30 130 70; magic::render3d")
set(_common -T "${TECH}" --width 1280 --height 800 --no-vsync)

function(run_app input capture out_var)
  execute_process(COMMAND "${APP}" ${_common} --run "${_setup}" --input "${input}" --capture "${capture}" --capture-frames 60
                  WORKING_DIRECTORY "${WORK}" OUTPUT_VARIABLE _out ERROR_VARIABLE _err RESULT_VARIABLE _rc
                  TIMEOUT 240)
  message("${_out}")
  if(NOT _err STREQUAL "")
    message("stderr: ${_err}")
  endif()
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "the fixture app exited with ${_rc}: ${_err}")
  endif()
  set(${out_var} "${_out}" PARENT_SCOPE)
endfunction()

# The overlay is shown with prisms on the drawn layers and its legend reads
# the dataset, the unit as given and the run.
function(shown out result_var)
  set(_ok FALSE)
  if(out MATCHES "hefesto: view3d overlay shown Current density, [1-9][0-9]* prisms"
     AND out MATCHES "hefesto: view3d overlay dataset current.density; legend mA/µm, [^;\n]+; source Run fixture-tran, approximate")
    if(NOT out MATCHES "hefesto: view3d overlay prisms within the drawn layers' heights")
      message(FATAL_ERROR "the current density prisms are not within the drawn layers' heights")
    endif()
    set(_ok TRUE)
  endif()
  set(${result_var} ${_ok} PARENT_SCOPE)
endfunction()

run_app("wait 4000" "${WORK}/probe.ppm" _probe)
if(NOT _probe MATCHES "hefesto: view3d overlay button at ([0-9]+) ([0-9]+) ([0-9]+) ([0-9]+)")
  message(FATAL_ERROR "the probe run did not report the overlay dropdown")
endif()
set(_left "${CMAKE_MATCH_1}")
math(EXPR _x "${CMAKE_MATCH_1} + ${CMAKE_MATCH_3} / 2")
math(EXPR _y "${CMAKE_MATCH_2} + ${CMAKE_MATCH_4} / 2")
math(EXPR _bottom "${CMAKE_MATCH_2} + ${CMAKE_MATCH_4}")
if(NOT _probe MATCHES "hefesto: view3d overlay entry Current density")
  message(FATAL_ERROR "the probe run did not list the Current density entry")
endif()
if(_probe MATCHES "hefesto: view3d overlay entry Current density[^\n]*\\(disabled\\)")
  message(FATAL_ERROR "Current density is disabled although the fixture source lists it")
endif()

set(_downs "")
foreach(_n RANGE 1 6)
  string(APPEND _downs "key Down; ")
  run_app("wait 4000; down ${_x},${_y}; up ${_x},${_y}; wait 600; ${_downs}key Return; wait 6000" "${OUT}" _run)
  shown("${_run}" _ok)
  if(_ok)
    message("view3d field capture: Current density after ${_n} Down")
    return()
  endif()
endforeach()
# Without keyboard navigation in the menu: a click on its fifth row (the
# menu opens under the button's left edge), for a few row heights.
foreach(_row 20 24 28 32 36)
  math(EXPR _ix "${_left} + 40")
  math(EXPR _iy "${_bottom} + ${_row} * 4 + ${_row} / 2")
  run_app("wait 4000; down ${_x},${_y}; up ${_x},${_y}; wait 600; down ${_ix},${_iy}; up ${_ix},${_iy}; wait 6000"
          "${OUT}" _run)
  shown("${_run}" _ok)
  if(_ok)
    message("view3d field capture: Current density after a click at row height ${_row}")
    return()
  endif()
endforeach()
message(FATAL_ERROR "the overlay dropdown did not reach Current density")
