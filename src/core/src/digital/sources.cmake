# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of the digital area (capabilities digital-flow-block-import,
# digital-flow-mixed-signal, digital-flow-run, digital-flow-results),
# included by src/core/CMakeLists.txt. Backend-free core code: no GPU, UI,
# Raven or process-spawning header (scripts/check_core_includes.py).
# Owner: SCAFFOLD (openspec/changes/m10-digital-flow/design.md D3): this file
# lists the shared files and includes one sources.cmake per module, each
# owned by its workstream and included only once it exists:
#   block/manifest/  BLOCK    (manifest types, reader, writer, path and name rules)
#   block/store/     BLOCK    (index, lazy load, the H1 resolver)
#   block/import/    IMPORT   (sources, MACROS entries, view inference, copy)
#   block/check/     IMPORT   (GDS scan, consistency checks 1-5)
#   block/pins/      IMPORT   (LEF summary, pin mapping)
#   block/rep/       IMPORT   (abstract and full representations, PDK and subcell rules)
#   block/attach/    PLACE    (attachments, DEF inspection, detach; tasks 4.6, 4.8)
#   block/update/    IMPORT   (update diff and commit)
#   place/           PLACE    (placement transform, names, halo)
#   supply/          PLACE    (supply maps and check, PDN_MACRO_CONNECTIONS, straps)
#   cmd/             SCAFFOLD (skeleton; one handler file per owner)
# Later rounds add config/ CONFIG, install/ run/ RUN, results/ reports/
# RESULTS, netlist/ export/ MIXED, each with its own sources.cmake.
# Add files to your module's sources.cmake; never edit this file.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/codes.cpp
  ${CMAKE_CURRENT_LIST_DIR}/not_implemented.cpp
  ${CMAKE_CURRENT_LIST_DIR}/platform.cpp
  ${CMAKE_CURRENT_LIST_DIR}/block/properties.cpp)

foreach(_digital_sub IN ITEMS block/manifest block/store block/import block/check block/pins block/rep
                              block/attach block/update place supply cmd
                              config install run results reports netlist export)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_digital_sub}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_digital_sub}/sources.cmake")
  endif()
endforeach()
