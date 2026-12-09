# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of tapeout/signoff (capability tapeout-signoff-checklist;
# openspec/changes/m13-tapeout-signoff/design.md D3). This directory holds
# the scaffold test (hefesto_tapeout_signoff_tests). Each subdirectory is
# owned by its workstream and is added only when it has a CMakeLists.txt,
# whose one line is
#   hefesto_add_area_tests(signoff_<sub> DATA_DIR tapeout/signoff/<sub>)
# building hefesto_signoff_<sub>_tests (data: tests/data/tapeout/signoff/<sub>):
#   model/ profile/ run/   MODEL
#   structure/             STRUCT
#   xml/ layers/           LAYERS
#   session/ drc/ antenna/ ENGINE
#   klayout/               KLAYOUT
#   providers/             PROVIDERS
#   pins/                  PINS
#   waivers/               WAIVE
#   report/                REPORT
#   cmd/                   CMD
#   view/                  SHELL
# Owner: SCAFFOLD. Never edit: the list already names every subdirectory.

hefesto_add_area_tests(tapeout_signoff DATA_DIR tapeout/signoff)

foreach(_signoff_sub IN ITEMS model profile run structure xml layers session drc antenna klayout providers cli
                              pins waivers report cmd view)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_signoff_sub}/CMakeLists.txt")
    add_subdirectory(${_signoff_sub})
  endif()
endforeach()
