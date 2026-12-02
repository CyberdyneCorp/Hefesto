# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/signoff (capability tapeout-signoff-checklist),
# included by src/core/src/tapeout/sources.cmake. Each subdirectory has its
# own sources.cmake, owned by its workstream
# (openspec/changes/m13-tapeout-signoff/design.md D3), included only when it
# exists so that a workstream creates its file without editing this one:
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
# Diagnostic codes: tapeout/signoff/codes.inc assembles <sub>/codes.inc.
# Owner: SCAFFOLD. Never edit: the list already names every subdirectory.

# The CORE-NOTIMPL-011 helper of the scaffold stubs (removed at the M13 exit).
target_sources(hefesto_core PRIVATE ${CMAKE_CURRENT_LIST_DIR}/not_implemented.cpp)

foreach(_signoff_sub IN ITEMS model profile run structure xml layers session drc antenna klayout providers
                              pins waivers report cmd view)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_signoff_sub}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_signoff_sub}/sources.cmake")
  endif()
endforeach()
