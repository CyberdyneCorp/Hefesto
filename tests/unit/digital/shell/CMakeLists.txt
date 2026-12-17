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
      digital_export_test.cpp
      digital_flow_config_test.cpp
      digital_flow_core_service_test.cpp
      digital_flow_launch_test.cpp
      digital_flow_progress_test.cpp
      digital_flow_run_service_test.cpp
      digital_import_test.cpp
      digital_place_supply_test.cpp
      digital_run_detail_test.cpp
      digital_runs_test.cpp
    LIBS
      hefesto::shell_desktop)
  # R2: the core adapter's tests run a real session over the hand-made block
  # fixtures (tests/unit/digital/data, block/block_fixture.hpp).
  target_compile_definitions(hefesto_digital_shell_tests PRIVATE
    HEFESTO_DIGITAL_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/unit/digital/data")
  # R3: the RUN adapter's tests start tools/golden/fake_librelane/fake_librelane.py
  # through the desktop's POSIX flow host; the results adapter reads the committed
  # LibreLane 3.0.17 spm run (tests/golden/DIGITAL/fixtures/librelane-3.0.17).
  target_compile_definitions(hefesto_digital_shell_tests PRIVATE HEFESTO_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  target_include_directories(hefesto_digital_shell_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")
endif()

# R3 (tasks 7.2, 10.4, 13.3, 13.4): window smoke tests of the Digital windows. The
# product app opens every Digital window through its window command (the same
# names as the menu's scripts, Q-DIGITAL-105) and renders frames; the --input
# script prints the run status, which names the last window opened. With no
# flow design selected, Run… opens Flow Designs; the progress view needs a
# started run and is not reached here (task 10.4 note). Labels and
# option as the other window smoke tests (desktop-window-x11 / -wayland,
# HEFESTO_TEST_DESKTOP_WINDOW), so the Linux desktop CI legs run them.
if(TARGET hefesto AND HEFESTO_TEST_DESKTOP_WINDOW)
  set(_digital_windows "hefesto::digital_blocks; hefesto::digital_supply; hefesto::digital_flow_designs; hefesto::digital_flow_installations; hefesto::digital_flow_run; hefesto::digital_runs; hefesto::digital_compare_runs; hefesto::digital_export_macro")
  foreach(_system x11 wayland)
    add_test(NAME "hefesto: the Digital windows open (${_system})"
             COMMAND hefesto --rects 100 --run "${_digital_windows}" --input "wait 200"
                     --capture "${CMAKE_CURRENT_BINARY_DIR}/digital-windows-${_system}.ppm" --capture-frames 6 --no-vsync)
    set_tests_properties("hefesto: the Digital windows open (${_system})" PROPERTIES
      LABELS "desktop-window;desktop-window-${_system}"
      ENVIRONMENT "RAVEN_WINDOW_SYSTEM=${_system}"
      PASS_REGULAR_EXPRESSION "run status .*Export Macro window opened"
      TIMEOUT 120)
  endforeach()
endif()
