# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of the tapeout area, shared by the four M13 tapeout changes
# (openspec/changes/m13-tapeout-shuttle/design.md D3). Each subdirectory is
# owned by its change and added only once it exists:
#   fill/      m13-tapeout-fill
#   sealring/  m13-tapeout-sealring
#   signoff/   m13-tapeout-signoff
#   shuttle/   m13-tapeout-shuttle
# Never edit this file; add tests to your subdirectory.

foreach(_tapeout_sub IN ITEMS fill sealring signoff shuttle)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_tapeout_sub}/CMakeLists.txt")
    add_subdirectory(${_tapeout_sub})
  endif()
endforeach()
