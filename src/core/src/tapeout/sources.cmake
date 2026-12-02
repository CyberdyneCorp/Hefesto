# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of the tapeout area, included by src/core/CMakeLists.txt. The area
# is shared by the four M13 tapeout changes (fill, sealring, signoff,
# shuttle; openspec/changes/m13-tapeout-shuttle/design.md D3,
# m13-tapeout-signoff/design.md D3). Whichever change merges first creates
# this shell; each change owns only its own subdirectory, whose
# sources.cmake is included when it exists, so any of the four can land
# without the others. Backend-free core code: no GPU, UI, Raven or process
# header (scripts/check_core_includes.py).
# Owner: the first tapeout SCAFFOLD to merge (m13-tapeout-signoff). Never
# edit: the list below already names all four subdirectories.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/codes.cpp
  ${CMAKE_CURRENT_LIST_DIR}/not_implemented.cpp)

foreach(_tapeout_sub IN ITEMS fill sealring signoff shuttle)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_tapeout_sub}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_tapeout_sub}/sources.cmake")
  endif()
endforeach()
