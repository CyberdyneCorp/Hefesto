# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of tapeout/shuttle (capability tapeout-shuttle-packages), included
# by tapeout/sources.cmake. Owner: SCAFFOLD
# (openspec/changes/m13-tapeout-shuttle/design.md D3): this file lists the
# shared shuttle files and includes one sources.cmake per subdirectory, each
# owned by its workstream and included only once it exists:
#   profile/  PROFILE  (model, reader, validator, diff, sources, registry)
#   meta/     META     (YAML subset, Tiny Tapeout info.yaml, IHP doc/info.json)
#   package/  PACKAGE  (paths, target folder, views, manifest, .zip, validation)
#   ports/    SCAFFOLD (sign-off, seal-ring and fill ports, stubs; adapters by INTEGRATION)
#   cmd/      CMD      (`shuttle` command, hefesto-cli --shuttle)
# Add files to your subdirectory's sources.cmake; never edit this file.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/not_implemented.cpp)

foreach(_shuttle_sub IN ITEMS profile meta package ports cmd)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_shuttle_sub}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_shuttle_sub}/sources.cmake")
  endif()
endforeach()
