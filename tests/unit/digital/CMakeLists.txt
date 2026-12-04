# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of the digital area (openspec/changes/m10-digital-flow/design.md
# D3). Owner: SCAFFOLD (this file and the scaffold tests here). Each
# subdirectory is owned by its workstream, added only once it has a
# CMakeLists.txt, and builds its own executable once it has a *_test.cpp
# (hefesto_digital_add_tests below):
#   block/        BLOCK, IMPORT   hefesto_digital_block_tests        manifest, store, import, checks, pins, representations, update
#   cmd/          SCAFFOLD, CLI   hefesto_digital_cmd_tests          `block`/`flow` commands, --block-import
#   hooks/        IMPORT          hefesto_digital_hooks_tests        hooks H1 (cell lookup) and H4 (GDS write)
#   place/        PLACE           hefesto_digital_place_tests
#   supply/       PLACE           hefesto_digital_supply_tests
#   attach/       PLACE           hefesto_digital_attach_tests       attachments, DEF inspection, detach
#   hooks_place/  PLACE           hefesto_digital_hooks_place_tests  hooks H2, H3, H5
#   shell/        SHELL           view-model tests (desktop builds)
# Hand-made fixtures (tiny LEF, GDS, DEF, run folders) live in data/ and are
# reached through HEFESTO_DIGITAL_DATA_DIR; tests never read
# tests/golden/DIGITAL (the golden workstream's).

hefesto_add_area_tests(digital)

# hefesto_digital_add_tests(<sub>): hefesto_digital_<sub>_tests from the
# *_test.cpp files of the calling directory, with HEFESTO_DIGITAL_DATA_DIR.
function(hefesto_digital_add_tests sub)
  hefesto_add_area_tests(digital_${sub} DATA_DIR digital/${sub})
  if(TARGET hefesto_digital_${sub}_tests)
    target_compile_definitions(hefesto_digital_${sub}_tests PRIVATE
      HEFESTO_DIGITAL_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/unit/digital/data")
    target_include_directories(hefesto_digital_${sub}_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")
  endif()
endfunction()

if(TARGET hefesto_digital_tests)
  target_compile_definitions(hefesto_digital_tests PRIVATE
    HEFESTO_DIGITAL_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/unit/digital/data")
endif()

foreach(_digital_sub IN ITEMS block cmd hooks place supply attach hooks_place shell)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_digital_sub}/CMakeLists.txt")
    add_subdirectory(${_digital_sub})
  endif()
endforeach()
