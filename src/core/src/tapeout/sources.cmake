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

# codes.cpp pulls the fragments in with __has_include, which a compiler cache
# in direct mode does not track: an object built before a fragment existed
# would be reused. The fragment list becomes part of codes.cpp's command line.
file(GLOB_RECURSE _tapeout_fragments CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_LIST_DIR}"
     "${CMAKE_CURRENT_LIST_DIR}/*codes.inc")
list(SORT _tapeout_fragments)
string(MD5 _tapeout_fragments_md5 "${_tapeout_fragments}")
set_property(SOURCE "${CMAKE_CURRENT_LIST_DIR}/codes.cpp" APPEND PROPERTY
             COMPILE_DEFINITIONS "HEFESTO_TAPEOUT_FRAGMENTS=0x${_tapeout_fragments_md5}")

foreach(_tapeout_sub IN ITEMS fill sealring signoff shuttle)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_tapeout_sub}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_tapeout_sub}/sources.cmake")
  endif()
endforeach()
