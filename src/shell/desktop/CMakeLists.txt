# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto_shell_desktop: C++20 wrapper over Raven's C API, and the desktop app
# executable "hefesto" (Linux and macOS). This directory is the ONLY place
# where Raven headers or types may appear (capability hefesto-architecture,
# requirement "App shells per platform"; P-11). Inside it, only
# src/raven_ui.cpp includes <Raven.h>. raven::raven is linked PRIVATE so that
# no Raven include path leaks to dependents; tests/unit/shell compiles every
# public header without Raven to keep it that way.
# Owner: SHELL (openspec/changes/m1-core-viewer/design.md D2).

add_library(hefesto_shell_desktop STATIC
  src/assets.cpp
  src/canvas_controller.cpp
  src/canvas_overlay.cpp
  src/color_panel.cpp
  src/command_bar_model.cpp
  src/core_command_sink.cpp
  src/drc_link.cpp
  src/drc_models.cpp
  src/drc_panel.cpp
  src/drc_window.cpp
  src/editing_models.cpp
  src/input_router.cpp
  src/layout_canvas.cpp
  src/main_window.cpp
  src/options.cpp
  src/pdk_job.cpp
  src/pdk_panel.cpp
  src/pdk_panel_model.cpp
  src/raven_ui.cpp
  src/screen_paint.cpp
  src/screen_models.cpp
  src/shell.cpp
  src/side_panels.cpp
  src/text_key_filter.cpp
  src/theme_tokens.cpp
  src/view_commands.cpp
  src/view_models.cpp)
add_library(hefesto::shell_desktop ALIAS hefesto_shell_desktop)

# M4 (openspec/changes/m4-scripting tasks 10.4, 10.5): the manager panels,
# text helper, layer toolbar and reorder dialog, the Tcl console and the
# native FilePicker host.
target_sources(hefesto_shell_desktop PRIVATE
  src/console_panel.cpp
  src/console_session.cpp
  src/file_picker_host.cpp
  src/m4_managers_window.cpp
  src/manager_panels.cpp
  src/manager_views.cpp
  src/tcl_completion.cpp
  src/tcl_console.cpp
  src/text_helper_view.cpp
  src/toolbar_views.cpp
  src/utility_windows.cpp)

# M4 (openspec/changes/m4-scripting tasks 10.1-10.3, SHELL-A): the menu
# bar, Place device and the PCell dialog, script consent and trust.
target_sources(hefesto_shell_desktop PRIVATE
  src/gui_script.cpp
  src/m4_window.cpp
  src/menu_bar_model.cpp
  src/pcell_dialog.cpp
  src/pcell_dialog_model.cpp
  src/script_consent_model.cpp)

# M4 (openspec/changes/m4-scripting tasks 11.2-11.7, CARRY): panel layout,
# key-binding sheet, label tool, minimap thumbnail, wiring HUD, scripted input.
target_sources(hefesto_shell_desktop PRIVATE
  src/input_script.cpp
  src/key_bindings_sheet.cpp
  src/key_bindings_view.cpp
  src/label_tool.cpp
  src/label_tool_view.cpp
  src/minimap.cpp
  src/panels_host.cpp
  src/panels_layout.cpp
  src/wiring_hud.cpp
  src/wiring_hud_view.cpp)

# M5 (openspec/changes/archive/2026-11-24-m5-mask-gds-cif task 12.2, SHELL): the host of long
# GDS and CIF reads and writes (progress, Interrupt, the deep-stack emit worker).
target_sources(hefesto_shell_desktop PRIVATE
  src/mask_job_host.cpp)

# M9 (openspec/changes/m9-lvs-simulation tasks 12.2, 12.3, 17.2, LVSFLOW): the LVS
# job host (progress, Interrupt), the replace flow (R3-11), the stale hook and the chip.
target_sources(hefesto_shell_desktop PRIVATE
  src/lvs_job_host.cpp
  src/lvs_status.cpp)

# M6 (openspec/changes/archive/2026-11-22-m6-lef-def-oasis tasks 14.1-14.3, SHELL): File > Open
# and drag and drop through the generic open path (format by content).
target_sources(hefesto_shell_desktop PRIVATE
  src/open_files.cpp)

# M10 (openspec/changes/m10-3d-view tasks 9.1, 9.2, 9.6, 13.2, SHELL): the 3D
# view tab (texture-mode viewport over the Vulkan mesh renderer, the layer
# stack panel, gestures, picking) and its view models.
target_sources(hefesto_shell_desktop PRIVATE
  src/view3d_models.cpp
  src/view3d_overlay.cpp
  src/view3d_overlay_view.cpp
  src/view3d_view.cpp)

# M8 (openspec/changes/m8-schematic tasks 13.1, 13.2, SHELL): the schematic
# editor's view models (canvas, symbol library browser, properties,
# hierarchy breadcrumb, net highlighting, netlist action, messages, the
# xschem-style key bindings, canvas input, symbol resolution off the UI
# thread, the system clipboard link) and the desktop install root (M8-D10).
# Without the desktop build, schematic_models/ builds the same view models
# without Raven and Vulkan for their tests.
target_sources(hefesto_shell_desktop PRIVATE
  src/schematic_bindings.cpp
  src/schematic_canvas.cpp
  src/schematic_clipboard.cpp
  src/schematic_input.cpp
  src/schematic_library.cpp
  src/schematic_panels.cpp
  src/schematic_symbols.cpp
  src/schematic_view.cpp)

# M10 (openspec/changes/m10-diff-collab tasks 11.2, 11.4-11.7, SHELL): the
# view models of the compare dialog, the visual diff, the Changes panel, the
# conflict resolver and the change-on-disk prompt. Without the desktop
# build, collab_models/ builds them for their tests.
target_sources(hefesto_shell_desktop PRIVATE
  src/collab_compare_model.cpp
  src/collab_resolver_model.cpp)

# M7 (openspec/changes/m7-extraction task 16.1, SHELL): the top bar's Extract
# button (view model, and its wiring in the main window).
target_sources(hefesto_shell_desktop PRIVATE
  src/extract_button.cpp
  src/m7_window.cpp)

# M10 (openspec/changes/m10-plot-route tasks 13.2, 13.3, SHELL): File > Export
# Image… (view model and dialog) and the maze helper panel (Options > Maze Router).
target_sources(hefesto_shell_desktop PRIVATE
  src/maze_helper_model.cpp
  src/maze_helper_panel.cpp
  src/maze_helper_window.cpp
  src/plot_export_dialog.cpp
  src/plot_export_model.cpp
  src/plot_export_window.cpp
  src/plot_route_job_host.cpp)

# M13 seal ring (openspec/changes/m13-tapeout-sealring tasks 11.1, 11.2, SHELL): the
# Seal Ring dialog's view model and its window.
target_sources(hefesto_shell_desktop PRIVATE
  src/sealring_dialog_model.cpp
  src/sealring_dialog.cpp)

# M13 shuttle export (openspec/changes/m13-tapeout-shuttle task 10.2, SHELL):
# the Export for Shuttle wizard's view model.
target_sources(hefesto_shell_desktop PRIVATE
  src/shuttle_wizard_model.cpp)

# M13 fill and density (openspec/changes/m13-tapeout-fill task 10.2, SHELL):
# the Fill & Density panel's view model and its long operation. Without the
# desktop build, tests/unit/shell/fill_models compiles them for their tests.
target_sources(hefesto_shell_desktop PRIVATE
  src/fill_density_model.cpp
  src/fill_density_job.cpp)

# POSIX host services (fcntl locks, file ownership/ctime, process liveness,
# posix_spawn process runner): hefesto::platform_posix, and the HTTPS Fetcher
# (URLSession or libcurl): hefesto::platform_net, both added by the root
# CMakeLists.txt.
target_include_directories(hefesto_shell_desktop
  PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>")
target_link_libraries(hefesto_shell_desktop
  PUBLIC
    hefesto::core
    hefesto::render_vk
  PRIVATE
    hefesto::platform_posix
    hefesto::platform_net
    hefesto_worker_host_posix
    raven::raven
    nlohmann_json::nlohmann_json)
hefesto_set_warnings(hefesto_shell_desktop)

# Development fallback for the asset folder (assets/: bundled fonts, icons);
# a build or install places assets/ next to the executable.
target_compile_definitions(hefesto_shell_desktop
  PRIVATE HEFESTO_SOURCE_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")

add_executable(hefesto
  src/main.cpp)
target_link_libraries(hefesto PRIVATE hefesto::shell_desktop)
hefesto_set_warnings(hefesto)

# M10 3D window check (openspec/changes/m10-3d-view tasks 5.1, 9.1, 13.2):
# a mesh built by view3d/mesh drawn by render::VulkanMesh3dRenderer into the
# offscreen target, shown through a Raven viewport in texture mode, with a
# pixel and pick check (a window smoke test in tests/unit/shell), and
# --bench-rects, which draws bench/view3d's synthetic region and prints frame
# times (its workload source is compiled in, read-only).
add_executable(hefesto-render3d-spike
  src/render3d_spike.cpp
  "${PROJECT_SOURCE_DIR}/bench/view3d/workloads.cpp")
target_include_directories(hefesto-render3d-spike PRIVATE "${PROJECT_SOURCE_DIR}/bench/view3d")
target_link_libraries(hefesto-render3d-spike PRIVATE hefesto::shell_desktop)
hefesto_set_warnings(hefesto-render3d-spike)

# Ship the bundled fonts (OFL-1.1, with their license texts) and icons next
# to the app: <build>/src/shell/desktop/assets/.
add_custom_command(TARGET hefesto POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${PROJECT_SOURCE_DIR}/assets/fonts" "$<TARGET_FILE_DIR:hefesto>/assets/fonts"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${PROJECT_SOURCE_DIR}/assets/icons" "$<TARGET_FILE_DIR:hefesto>/assets/icons"
  VERBATIM)
# The schematic system symbol library (Apache-2.0; XSCHEM_SHAREDIR is
# <CAD_ROOT>/assets/schematic, openspec/changes/m8-schematic design D8).
add_custom_command(TARGET hefesto POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${PROJECT_SOURCE_DIR}/assets/schematic" "$<TARGET_FILE_DIR:hefesto>/assets/schematic"
  VERBATIM)

# Install tree (M8 task 13.2; M8-D10): the desktop app next to hefesto-cli
# in <prefix>/bin, the fonts and icons where load_assets finds them from the
# executable's folder (<prefix>/share/hefesto/assets, assets.hpp), and the
# schematic system library under <prefix>/assets/schematic, the install root
# app::install_root_for_executable gives for <prefix>/bin (src/cli installs
# the same folder for hefesto-cli; installing it twice is harmless).
include(GNUInstallDirs)
install(TARGETS hefesto RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY "${PROJECT_SOURCE_DIR}/assets/fonts" "${PROJECT_SOURCE_DIR}/assets/icons"
        DESTINATION ${CMAKE_INSTALL_DATADIR}/hefesto/assets)
install(DIRECTORY "${PROJECT_SOURCE_DIR}/assets/schematic" DESTINATION assets)

# M9 R9 (openspec/changes/m9-lvs-simulation task 17.2, LVS half, SHELL): the LVS
# result browser (rows, card), cross-probing (layout highlights, schematic
# objects) and the main window's LVS chip, browser and Run LVS wiring.
target_sources(hefesto_shell_desktop PRIVATE
  src/lvs_browser.cpp
  src/lvs_panel.cpp
  src/lvs_probe.cpp
  src/lvs_window.cpp)

# M10 (openspec/changes/m10-digital-flow tasks 7.2, 7.3, SHELL): the digital-flow
# block screens' view models (Blocks panel, Block Inspector, Import Block sheet,
# Place Block dialog, Supply panel), the digital job host, the Digital menu and
# the halo overlay's provider.
target_sources(hefesto_shell_desktop PRIVATE
  src/digital_block_inspector_model.cpp
  src/digital_block_service.cpp
  src/digital_blocks_model.cpp
  src/digital_halo_overlay.cpp
  src/digital_import_model.cpp
  src/digital_job_host.cpp
  src/digital_menu.cpp
  src/digital_place_model.cpp
  src/digital_supply_model.cpp)

# M9 R10 (openspec/changes/m9-lvs-simulation task 17.2, Waveforms half, SHELL): the
# waveform viewer model, waveform cross-probing, the Simulate button and testbench
# panel, and the main window's Waveforms tab wiring.
target_sources(hefesto_shell_desktop PRIVATE
  src/sim_simulate.cpp
  src/waveform_model.cpp
  src/waveform_panel.cpp
  src/waveform_probe.cpp
  src/waveform_window.cpp)

# M9 R11 (openspec/changes/m9-lvs-simulation task 17.2, VIEWS): the viewer commands
# (`sim view`, `sim cursor`, `sim probe -selection`), views.json, and the run-set,
# corner, Monte Carlo and yield views with their card.
target_sources(hefesto_shell_desktop PRIVATE
  src/runset_panel.cpp
  src/runset_view.cpp
  src/waveform_commands.cpp
  src/waveform_views.cpp)

# M10 R2 (openspec/changes/m10-digital-flow tasks 4.8, 7.2, 7.3, SHELL): the core
# adapter of the block service, the block screens and their main-window wiring.
target_sources(hefesto_shell_desktop PRIVATE
  src/digital_core_service.cpp
  src/digital_halo_paint.cpp
  src/digital_screens.cpp
  src/digital_window.cpp)

# M10 R2 (openspec/changes/m10-digital-flow tasks 10.2-10.4, 13.2, SHELL): the flow
# screens' view models over the CONFIG, RUN and RESULTS service interfaces
# (Flow Designs list, configuration editor, installations and launch sheets,
# consent, the run watcher and progress view, the Runs window's Summary and
# Metrics tabs).
target_sources(hefesto_shell_desktop PRIVATE
  src/digital_flow_config_model.cpp
  src/digital_flow_launch_model.cpp
  src/digital_flow_progress_model.cpp
  src/digital_flow_service.cpp
  src/digital_runs_model.cpp)

# M10 R2 integration (openspec/changes/m10-digital-flow tasks 10.2, 13.2): the
# core adapters of the configuration and results services.
target_sources(hefesto_shell_desktop PRIVATE
  src/digital_flow_core_service.cpp)
# M10 R3 (openspec/changes/m10-digital-flow tasks 10.4, 13.3, 13.4, SHELL): the RUN
# adapter, the Logs/Violations/Compare and Export Macro view models and their
# adapters, and the flow and results screens.
target_sources(hefesto_shell_desktop PRIVATE
  src/digital_export_core_service.cpp
  src/digital_export_model.cpp
  src/digital_flow_run_service.cpp
  src/digital_flow_screens.cpp
  src/digital_run_detail_model.cpp)
# M13 operations (openspec/changes/m13-operations tasks 15.1-15.3, SHELL): the
# first-launch Privacy and updates sheet and the network gate, Settings >
# Privacy & Updates with the preview sheet, the New Project wizard, and their
# menu items; view models core-free, tested in tests/unit/shell.
target_sources(hefesto_shell_desktop PRIVATE
  src/onboarding_menu.cpp
  src/onboarding_wizard_model.cpp
  src/onboarding_wizard_window.cpp
  src/ops_desktop_screens.cpp
  src/ops_first_launch_model.cpp
  src/ops_first_launch_sheet.cpp
  src/ops_menu.cpp
  src/ops_settings_model.cpp
  src/ops_settings_window.cpp
  src/ops_window_support.cpp)

# M13 operations (openspec/changes/m13-operations task 5.2, SHELL part): the
# desktop installs the crash handler and the operations services in main().
target_link_libraries(hefesto PRIVATE hefesto::platform_ops)
# ENDPOINT (m11-agent-mcp-server task 11.2): McpEndpoint (src/mcp_endpoint.cpp),
# built as hefesto::mcp_endpoint by src/platform_posix/CMakeLists.txt so the
# headless tests link it without the desktop.
target_link_libraries(hefesto_shell_desktop PUBLIC hefesto::mcp_endpoint)

# M11 MCP server (openspec/changes/m11-agent-mcp-server tasks 17.2-17.4, SHELL): the
# Agent menu and its window commands, the status chip, the MCP Server sheet, the
# approval card and the desktop approver, the MCP Activity panel, the scratch review,
# the touched-region highlight and the ports they use (mcp_ports.hpp).
target_sources(hefesto_shell_desktop PRIVATE
  src/mcp_activity_model.cpp
  src/mcp_agent_menu.cpp
  src/mcp_approval_model.cpp
  src/mcp_desktop_approver.cpp
  src/mcp_highlight.cpp
  src/mcp_ports.cpp
  src/mcp_scratch_model.cpp
  src/mcp_sheet_model.cpp)
# Round 3 (tasks 17.2-17.4): the main window's wiring of the endpoint, the Raven screens
# (sheet, approval card, highlight, activity panel, scratch review) and the window's part.
target_sources(hefesto_shell_desktop PRIVATE
  src/mcp_screens.cpp
  src/mcp_window.cpp
  src/mcp_window_wiring.cpp)

# M13 (openspec/changes/m13-plugins design D7, task 6.5, LOADER): the POSIX
# native-plugin loader shared with hefesto-cli; the crash breadcrumb file
# (FAULT, Q-PLUGIN-21) the desktop's plugin start-up maps the same way.
target_sources(hefesto_shell_desktop PRIVATE ${PROJECT_SOURCE_DIR}/src/cli/plugin_loader_posix.cpp
                                             ${PROJECT_SOURCE_DIR}/src/cli/plugin_breadcrumb_posix.cpp)

# M13 sign-off (openspec/changes/m13-tapeout-signoff tasks 15.2, 16.2, 16.3, HOSTS and SHELL): the
# POSIX ExternalToolRunner shared with hefesto-cli (the same source, design D8), Window > Sign-off and
# the Sign-off panel over the toolkit-free SignoffPanelSession.
target_sources(hefesto_shell_desktop PRIVATE
  src/signoff_menu.cpp
  src/signoff_panel.cpp
  src/signoff_tool_runner.cpp
  ${PROJECT_SOURCE_DIR}/src/cli/external_tool_runner_posix.cpp)
