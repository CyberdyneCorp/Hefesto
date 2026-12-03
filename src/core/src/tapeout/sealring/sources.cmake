# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/sealring (capability tapeout-seal-ring), included by
# src/core/src/tapeout/sources.cmake. Owner: SCAFFOLD
# (openspec/changes/m13-tapeout-sealring/design.md D3): this file lists the
# shared files and includes one sources.cmake per subdirectory, each owned
# by its workstream:
#   recipe/  RECIPE
#   sky130/  SKY
#   ihp/     IHP
#   gf180/   GF
#   place/   WRAP
#   cmd/     CMD
# Add files to your subdirectory's sources.cmake; never edit this file.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/not_implemented.cpp)

foreach(_sealring_sub IN ITEMS recipe sky130 ihp gf180 place cmd)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_sealring_sub}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_sealring_sub}/sources.cmake")
  endif()
endforeach()
