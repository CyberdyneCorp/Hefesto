// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Digital menu (board docs/design/mockups/DigitalBlocks.dc.html pin 10;
// openspec/changes/m10-digital-flow task 7.2, design D14, Q-DIGITAL-33
// approved 2026-12-03: one Digital menu, a Blocks side panel and later a
// Runs window). Round 1 holds the block items: Blocks (the side panel),
// Import Block…, Place Block…, Supply… and the Show Halo check item; the
// run and results items join it in R2 and R3 (no disabled placeholders).
// On iPadOS Import Block… is disabled in place with DIGITAL-BLOCK-011's
// text (capability digital-flow-block-import "Platform availability").
//
// The items' scripts are window actions, not Tcl (as File > Export Image…):
// the main window opens the panel, sheet or dialog for them. Show Halo
// toggles the option variable kDigitalHaloVariable, which the halo overlay
// reads. The menu sits with Magic's wrapper menus, before the PDK divider.
//
// Toolkit-free and unit-tested. Owner: SHELL.

#pragma once

#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/shell/menu_bar_model.hpp"

namespace hefesto::shell::digital {

inline constexpr std::string_view kDigitalMenuTitle = "Digital";
inline constexpr std::string_view kBlocksPanelScript = "hefesto::digital_blocks";
inline constexpr std::string_view kImportBlockScript = "hefesto::digital_import_block";
inline constexpr std::string_view kPlaceBlockScript = "hefesto::digital_place_block";
inline constexpr std::string_view kSupplyPanelScript = "hefesto::digital_supply";
// Round 3 (tasks 10.4, 13.3, 13.4; Q-DIGITAL-33): the run and results items.
inline constexpr std::string_view kFlowDesignsScript = "hefesto::digital_flow_designs";
inline constexpr std::string_view kFlowInstallationsScript = "hefesto::digital_flow_installations";
inline constexpr std::string_view kFlowRunScript = "hefesto::digital_flow_run";
inline constexpr std::string_view kRunsWindowScript = "hefesto::digital_runs";
inline constexpr std::string_view kCompareRunsScript = "hefesto::digital_compare_runs";
inline constexpr std::string_view kExportMacroScript = "hefesto::digital_export_macro";
/// Show Halo's option variable (a check item: `set ::Hefesto(digital_halo) 0|1`).
inline constexpr std::string_view kDigitalHaloVariable = "Hefesto(digital_halo)";

struct DigitalMenuInputs {
  bool ipad = false;          // iPadOS: import, run and export disabled (DIGITAL-BLOCK-011, DIGITAL-RUN-001)
  bool halo_shown = false;    // Show Halo's check state
  bool has_blocks = true;     // Place Block… needs an indexed block (the window passes the index state)
};

/// The Digital menu.
[[nodiscard]] MenuBarMenu digital_menu(const DigitalMenuInputs& inputs);

/// Inserts the Digital menu after Magic's wrapper menus (before the PDK
/// divider) and moves the divider; replaces an existing Digital menu.
void add_digital_menu(MenuBarView& view, const DigitalMenuInputs& inputs);

/// True for the Digital menu's window actions.
[[nodiscard]] bool is_digital_action(std::string_view script);

/// The window actions in menu order, with their labels (the window commands
/// registered under the same names, so a script or the window smoke test
/// opens a window as the menu does).
[[nodiscard]] std::vector<std::pair<std::string_view, std::string_view>> digital_window_actions();

}  // namespace hefesto::shell::digital
