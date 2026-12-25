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
# started run and is reached by the R4 test below. Labels and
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

# R4 (task 10.4): the progress view on the desktop. A set-up test builds a
# design, a PDK store and the user preferences the desktop loads at startup
# (the fake librelane registered by hefesto-cli and the consent of an earlier
# session: progress_smoke_setup.py); the app then starts a run with `flow run`
# and selects the design in Flow Designs through the window command's design
# argument (Q-DIGITAL-120), which re-attaches the live run and opens its
# progress view, as a click on the design's row does. The fake runs 20 steps
# of 0.5 s; the run status names the run whose progress window opened.
find_package(Python3 3.11 COMPONENTS Interpreter QUIET)
if(TARGET hefesto AND TARGET hefesto-cli AND HEFESTO_TEST_DESKTOP_WINDOW AND Python3_FOUND)
  foreach(_system x11 wayland)
    set(_out "${CMAKE_CURRENT_BINARY_DIR}/progress-smoke-${_system}")
    add_test(NAME "hefesto: progress smoke set-up (${_system})"
             COMMAND Python3::Interpreter -I "${CMAKE_CURRENT_SOURCE_DIR}/progress_smoke_setup.py"
                     "${PROJECT_SOURCE_DIR}" "${_out}" $<TARGET_FILE:hefesto-cli>)
    set_tests_properties("hefesto: progress smoke set-up (${_system})" PROPERTIES
      FIXTURES_SETUP "digital_progress_${_system}"
      LABELS "desktop-window;desktop-window-${_system}")
    add_test(NAME "hefesto: the flow progress window opens for a running flow (${_system})"
             COMMAND hefesto --rects 100
                     --run "flow run ${_out}/project/spm -tag SMOKE; hefesto::digital_flow_designs spm"
                     --input "wait 200"
                     --capture "${_out}/progress.ppm" --capture-frames 6 --no-vsync
             WORKING_DIRECTORY "${_out}/project")
    set_tests_properties("hefesto: the flow progress window opens for a running flow (${_system})" PROPERTIES
      FIXTURES_REQUIRED "digital_progress_${_system}"
      LABELS "desktop-window;desktop-window-${_system}"
      ENVIRONMENT "RAVEN_WINDOW_SYSTEM=${_system};HOME=${_out}/home;XDG_STATE_HOME=${_out}/state;PDK_ROOT=${_out}/pdks"
      PASS_REGULAR_EXPRESSION "run status .*progress window opened for run SMOKE"
      TIMEOUT 120)
  endforeach()
endif()
