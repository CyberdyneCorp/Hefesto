# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of the plow area (capability plow; openspec/changes/m12-plowing
# design D3), included by src/core/CMakeLists.txt. Each module directory has
# its own sources.cmake, owned by its workstream:
#   tech/            PTECH  (plowing rule tables, techshow; the `plowing`
#                            section reader is tech/plowing_section.cpp and
#                            the rule builders drc/rules/keywords_plow.cpp, J3)
#   plane/ queue/    PLANE  (working planes, trails, the edge queue)
#   rules/ engine/   ENGINE (search primitives, the 24 rules, edge
#                            processing; engine/apply.* WRITE, SEL)
#   jogs/            JOG    (straightening)
#   cmd/             CMD    (`plow`, `straighten`, `*plow techshow`, settings)
# Add files to your module's sources.cmake; never edit this file.
# Owner: SCAFFOLD.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/codes.cpp
  ${CMAKE_CURRENT_LIST_DIR}/not_implemented.cpp)

foreach(_plow_module IN ITEMS tech plane queue rules engine jogs cmd)
  include("${CMAKE_CURRENT_LIST_DIR}/${_plow_module}/sources.cmake")
endforeach()
