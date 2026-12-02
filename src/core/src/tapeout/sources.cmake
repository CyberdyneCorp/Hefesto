# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of the tapeout area, included by src/core/CMakeLists.txt. The area
# is shared by the four M13 tapeout changes (protocol of
# openspec/changes/m13-tapeout-shuttle/design.md D3); each owns one
# subdirectory, included here only once it exists:
#   fill/      m13-tapeout-fill      (TAPEOUT-FILLGEN-*, TAPEOUT-DENSITY-*)
#   sealring/  m13-tapeout-sealring  (TAPEOUT-SEALRING-*)
#   signoff/   m13-tapeout-signoff   (TAPEOUT-SIGNOFF-*)
#   shuttle/   m13-tapeout-shuttle   (TAPEOUT-SHUTTLE-*)
# Add files to your subdirectory's sources.cmake; never edit this file.
# Backend-free core code: no GPU, UI or Raven header
# (scripts/check_core_includes.py).

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/codes.cpp)

foreach(_tapeout_sub IN ITEMS fill sealring signoff shuttle)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_tapeout_sub}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_tapeout_sub}/sources.cmake")
  endif()
endforeach()
