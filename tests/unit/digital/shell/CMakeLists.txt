# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# View-model tests of the digital-flow desktop screens (tests/unit/digital/shell/;
# openspec/changes/m10-digital-flow tasks 7.2, 7.3). Owner: SHELL. The Blocks
# panel and inspector, the Import Block sheet and the digital job host, the
# Place Block dialog, the Supply panel, the halo overlay and the Digital menu,
# headless over a fake DigitalBlockService; R2 adds the core adapter (against
# a real session) and the flow screens (tasks 10.2-10.4, 13.2) over fake
# CONFIG, RUN and RESULTS services. Desktop builds only (the view
# models live in hefesto_shell_desktop).

if(TARGET hefesto_shell_desktop)
  hefesto_add_unit_test(hefesto_digital_shell_tests
    SOURCES
      digital_blocks_test.cpp
      digital_core_service_test.cpp
      digital_flow_config_test.cpp
      digital_flow_core_service_test.cpp
      digital_flow_launch_test.cpp
      digital_flow_progress_test.cpp
      digital_import_test.cpp
      digital_place_supply_test.cpp
      digital_runs_test.cpp
    LIBS
      hefesto::shell_desktop)
  # R2: the core adapter's tests run a real session over the hand-made block
  # fixtures (tests/unit/digital/data, block/block_fixture.hpp).
  target_compile_definitions(hefesto_digital_shell_tests PRIVATE
    HEFESTO_DIGITAL_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/unit/digital/data")
  target_include_directories(hefesto_digital_shell_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")
endif()
