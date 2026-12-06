# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of the ops area (crash reports, telemetry, updates, system
# requirements, new projects and templates, tutorials and command help;
# openspec/changes/m13-operations design D3, Q-TAPEOUT-125), included by
# src/core/CMakeLists.txt. Each module directory has its own sources.cmake,
# owned by its workstream and included here only once it exists:
#   consent/    CONSENT    (settings keys, consent resolution, first launch, preview)
#   crash/      CRASH      (raw record, report builder, store)
#   telemetry/  TELEMETRY  (counters, daily records, queue)
#   update/     UPDATE     (manifest, signature line, key ring, policy, install plan)
#   sysreq/     SYSREQ     (requirements table, check_system)
#   net/        NET        (endpoints, endpoint policy, upload scheduler)
#   project/    PROJECT    (`project new`, project writer)
#   templates/  PROJECT    (template model, reader, registry, instantiation)
#   tutorial/   TUTORIAL   (tutorial model, reader, step checks)
#   help/       HELP       (command help tables, formatter, search)
#   cmd/        each workstream its own command file
# Add files to your module's sources.cmake; never edit this file.
# Backend-free core code: no GPU, UI, Raven, signal, socket or process
# header (scripts/check_core_includes.py); platform code lives in
# src/platform_ops/ behind hefesto/ops/ports.hpp.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/codes.cpp
  ${CMAKE_CURRENT_LIST_DIR}/not_implemented.cpp
  ${CMAKE_CURRENT_LIST_DIR}/ports.cpp
  ${CMAKE_CURRENT_LIST_DIR}/state.cpp)

# codes.cpp pulls the fragments in with __has_include, which a compiler cache
# in direct mode does not track: an object built before a fragment existed
# would be reused. The fragment list becomes part of codes.cpp's command line.
file(GLOB_RECURSE _ops_fragments CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_LIST_DIR}"
     "${CMAKE_CURRENT_LIST_DIR}/*codes.inc")
list(SORT _ops_fragments)
string(MD5 _ops_fragments_md5 "${_ops_fragments}")
set_property(SOURCE "${CMAKE_CURRENT_LIST_DIR}/codes.cpp" APPEND PROPERTY
             COMPILE_DEFINITIONS "HEFESTO_OPS_FRAGMENTS=0x${_ops_fragments_md5}")

foreach(_ops_module IN ITEMS consent crash telemetry update sysreq net project templates tutorial help cmd)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_ops_module}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_ops_module}/sources.cmake")
  endif()
endforeach()
