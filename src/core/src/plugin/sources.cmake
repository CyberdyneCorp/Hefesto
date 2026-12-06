# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Sources of the plugin area (capabilities plugin-api, plugin-sdk,
# plugin-packaging-and-distribution, plugin-security-and-platforms;
# openspec/changes/m13-plugins design D3), included by
# src/core/CMakeLists.txt. Each module directory has its own sources.cmake,
# owned by its workstream; later rounds' modules are included once their
# sources.cmake exists:
#   abi/ diag/            ABI       (round 1)
#   manifest/             MANIFEST  (round 1)
#   registry/ loader/     LOADER    (round 1)
#   perm/                 PERM      (round 1)
#   bridge/               CMD       (round 1)
#   cmd/ io/ snapshot/    IO        (round 1)
#   fault/ thread/        FAULT, THREAD  script/ SCRIPT  panel/ PANEL
#   overlay/ OVERLAY      (round 2)
#   check/ CHECK  pdk/ PDKADAPT  package/ crypto/ PACKAGE  (round 3)
#   catalog/ CATALOG  view/ SHELL  (round 4)
# Add files to your module's sources.cmake; never edit this file.
# Backend-free core code: no dlfcn, Mach-O, GPU, UI, Raven or process header
# (scripts/check_core_includes.py); native loading is a host service.
# The C ABI comes from hefesto::plugin_abi (src/sdk/include/hefesto/plugin.h).
# Owner: SCAFFOLD.

target_sources(hefesto_core PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/codes.cpp
  ${CMAKE_CURRENT_LIST_DIR}/not_implemented.cpp)

# hefesto/plugin/** headers include hefesto/plugin.h, so the ABI target is
# part of the core's public interface.
target_link_libraries(hefesto_core PUBLIC hefesto::plugin_abi)

foreach(_plugin_module IN ITEMS abi diag manifest registry loader perm bridge cmd io snapshot
                                fault thread script panel overlay check pdk package crypto catalog view)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_plugin_module}/sources.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/${_plugin_module}/sources.cmake")
  endif()
endforeach()
