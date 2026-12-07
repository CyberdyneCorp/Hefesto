# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of the plugin area (openspec/changes/m13-plugins design D3):
# one executable hefesto_plugin_tests from every *_test.cpp in the module
# subdirectories below, so each workstream adds its tests as files in its
# own subdirectory without editing this file:
#   scaffold/ (SCAFFOLD)  abi/ diag/ (ABI)  manifest/ (MANIFEST)
#   registry/ loader/ cli/ (LOADER)  perm/ (PERM)  bridge/ (CMD)
#   cmd/ io/ snapshot/ (IO)
# fixtures/ (SAMPLES) holds fixture plugins, built by its own CMakeLists.txt
# when it exists; later rounds add their module directory to the list.
# Includes resolve from this directory ("abi/test_slot.hpp").
# Owner: SCAFFOLD. Never edit for new tests.

set(_plugin_test_modules scaffold abi diag manifest registry loader perm bridge cmd io snapshot cli
                         fault thread script panel overlay check pdk package crypto catalog view)
set(_plugin_test_sources)
foreach(_module IN LISTS _plugin_test_modules)
  file(GLOB _module_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${_module}/*_test.cpp")
  list(APPEND _plugin_test_sources ${_module_sources})
endforeach()
list(SORT _plugin_test_sources)

hefesto_add_unit_test(hefesto_plugin_tests SOURCES ${_plugin_test_sources} LIBS hefesto::core)
target_compile_definitions(hefesto_plugin_tests PRIVATE
  HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  HEFESTO_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data/plugin")
target_include_directories(hefesto_plugin_tests PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/unit/common"
  "${CMAKE_CURRENT_SOURCE_DIR}")

foreach(_subdir IN ITEMS fixtures abi cli)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_subdir}/CMakeLists.txt")
    add_subdirectory(${_subdir})
  endif()
endforeach()
