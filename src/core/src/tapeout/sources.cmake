# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of the tapeout area (M13: fill and density, seal rings, the
# sign-off checklist, shuttle packages), included by src/core/CMakeLists.txt.
# Backend-free core code: no GPU, UI or Raven header
# (scripts/check_core_includes.py).
# Owner: shared by the four M13 tapeout changes under the protocol of
# openspec/changes/m13-tapeout-shuttle/design.md D3: whichever lands first
# creates this file; each change adds only its own subdirectory, which has
# its own sources.cmake owned by that change:
#   fill/      m13-tapeout-fill
#   sealring/  m13-tapeout-sealring
#   signoff/   m13-tapeout-signoff
#   shuttle/   m13-tapeout-shuttle
# Never edit this file to add a subdirectory: the list below already names
# all four, each included only once it exists.
# Floating point: hefesto_core is compiled with -ffp-contract=off (PUBLIC,
# src/core/CMakeLists.txt), which covers these sources.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/codes.cpp)

foreach(_tapeout_sub IN ITEMS fill sealring signoff shuttle)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_tapeout_sub}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_tapeout_sub}/sources.cmake")
  endif()
endforeach()
