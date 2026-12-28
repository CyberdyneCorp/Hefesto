# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of the reliability area (capabilities reliability-em-rules,
# reliability-ir-drop, reliability-em-check, reliability-visualization;
# openspec/changes/m10-reliability design D3), included by
# src/core/CMakeLists.txt. Backend-free core code: no GPU, UI, Raven or
# process header (scripts/check_core_includes.py). Each module directory has
# its own sources.cmake, owned by its workstream:
#   rules/    RULES     network/  NETWORK   solver/  SOLVER
#   ir/       IR        devcur/   DEVCUR    em/      EM
#   store/    IR (writer), VIS (reader)     vis/     VIS
#   cmd/      IR, EM, RULES                 signoff/ SIGNOFF
# Add files to your module's sources.cmake; never edit this file.
# Floating point: hefesto_core is compiled with -ffp-contract=off (PUBLIC,
# src/core/CMakeLists.txt), which covers the solver (design D7).
# Owner: SCAFFOLD.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/codes.cpp
  ${CMAKE_CURRENT_LIST_DIR}/not_implemented.cpp)

foreach(_rel_module IN ITEMS rules network solver ir devcur em store vis cmd signoff)
  include("${CMAKE_CURRENT_LIST_DIR}/${_rel_module}/sources.cmake")
endforeach()
