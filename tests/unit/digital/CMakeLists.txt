# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of the digital area (openspec/changes/m10-digital-flow/design.md
# D3). Owner: SCAFFOLD (this file and the scaffold tests here). Each
# subdirectory is owned by its workstream and added once it has a
# CMakeLists.txt; its *_test.cpp files are compiled into the one executable
# hefesto_digital_tests (hefesto_digital_add_tests below), which keeps the
# CI legs' build trees small (each test executable links the whole core):
#   block/        BLOCK, IMPORT   manifest, store, import, checks, pins, representations, update
#   cmd/          SCAFFOLD, CLI   `block`/`flow` commands, --block-import
#   hooks/        IMPORT          hooks H1 (cell lookup) and H4 (GDS write)
#   place/        PLACE
#   supply/       PLACE
#   attach/       PLACE           attachments, DEF inspection, detach
#   hooks_place/  PLACE           hooks H2, H3, H5
#   shell/        SHELL           view-model tests (desktop builds; their own executable)
# Hand-made fixtures (tiny LEF, GDS, DEF, run folders) live in data/ and are
# reached through HEFESTO_DIGITAL_DATA_DIR; tests never read
# tests/golden/DIGITAL (the golden workstream's).

hefesto_add_area_tests(digital)

# hefesto_digital_add_tests(<sub>): adds the *_test.cpp files of the calling
# directory to hefesto_digital_tests.
function(hefesto_digital_add_tests sub)
  file(GLOB _sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp")
  if(_sources AND TARGET hefesto_digital_tests)
    target_sources(hefesto_digital_tests PRIVATE ${_sources})
  endif()
endfunction()

if(TARGET hefesto_digital_tests)
  target_compile_definitions(hefesto_digital_tests PRIVATE
    HEFESTO_DIGITAL_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/unit/digital/data")
  target_include_directories(hefesto_digital_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
endif()

foreach(_digital_sub IN ITEMS block cmd hooks place supply attach hooks_place shell config run results mixed)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_digital_sub}/CMakeLists.txt")
    add_subdirectory(${_digital_sub})
  endif()
endforeach()
