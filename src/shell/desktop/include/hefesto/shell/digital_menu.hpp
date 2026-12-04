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

#include "hefesto/shell/menu_bar_model.hpp"

namespace hefesto::shell::digital {

inline constexpr std::string_view kDigitalMenuTitle = "Digital";
inline constexpr std::string_view kBlocksPanelScript = "hefesto::digital_blocks";
inline constexpr std::string_view kImportBlockScript = "hefesto::digital_import_block";
inline constexpr std::string_view kPlaceBlockScript = "hefesto::digital_place_block";
inline constexpr std::string_view kSupplyPanelScript = "hefesto::digital_supply";
/// Show Halo's option variable (a check item: `set ::Hefesto(digital_halo) 0|1`).
inline constexpr std::string_view kDigitalHaloVariable = "Hefesto(digital_halo)";

struct DigitalMenuInputs {
  bool ipad = false;          // iPadOS: import disabled (DIGITAL-BLOCK-011)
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

}  // namespace hefesto::shell::digital
