// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop menu bar (board docs/design/mockups/M4-Menu-Bar.dc.html;
// openspec/changes/m4-scripting/design.md D13; capabilities ui-gui-managers
// "Wrapper menus", pcell-toolkit "Toolkit menu hooks",
// scripting-pdk-integration "Wrapper widget operations in PDK menu
// callbacks"). One model, two renderings: Raven's MenuBar is the native
// NSMenu bar on macOS and a 30 px bar in the window on Linux.
//
// The menus are Magic's wrapper menus (gui::WrapperMenuModel) with the
// items PDK scripts inserted through intercepted widget calls
// (script::MenuModel: Import SPICE in File, DRC Routing in Drc), then,
// after a divider, the PDK's toolkit menus (pcell::ToolkitMenus: Devices 1,
// Devices 2) in creation order. Every item carries the Tcl script it runs
// in the project's interpreter, so each choice is a logged command.
//
// Toolkit-free and unit-tested.
//
// Owner: SHELL (design D2).

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/gui/managers.hpp"
#include "hefesto/pcell/framework/menus.hpp"
#include "hefesto/script/pdk/widgets.hpp"
#include "hefesto/script/types.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::shell {

struct MenuBarItem {
  enum class Kind : std::uint8_t { command, check, separator };
  Kind kind = Kind::command;
  std::string label;        // Magic's label, double spaces collapsed
  std::string script;       // what choosing it runs (Tcl, in the project's interpreter)
  std::string accelerator;  // the key macro whose text equals the command ("d", "^L"); empty: none
  std::string variable;     // check items: the option variable (Opts(...), Winopts(...))
  bool checked = false;
  bool enabled = true;
  bool pdk = false;         // added by a PDK script (the "PDK" chip)
  std::string tooltip;      // disabled items: the milestone ("3D Display: arrives in M10")

  /// The status-bar text and accessible description: "<label> · <command>".
  [[nodiscard]] std::string description() const;

  friend bool operator==(const MenuBarItem&, const MenuBarItem&) = default;
};

struct MenuBarMenu {
  std::string title;
  std::vector<MenuBarItem> items;
  bool pdk = false;    // a toolkit menu (after the divider, ember tint)
  std::string source;  // toolkit menus: the first row ("Devices 1 · pdk1")

  friend bool operator==(const MenuBarMenu&, const MenuBarMenu&) = default;
};

struct MenuBarView {
  std::vector<MenuBarMenu> menus;
  /// Index of the first toolkit menu (menus.size() when there is none).
  std::size_t divider = 0;

  friend bool operator==(const MenuBarView&, const MenuBarView&) = default;
};

/// What the bar shows besides the models.
struct MenuBarInputs {
  /// The window frame (".layout1"): toolkit menus of other frames are not shown.
  std::string frame = ".layout1";
  /// The current value of an option variable (check items); nullopt: unset (off).
  std::function<std::optional<bool>(std::string_view variable)> option;
  /// The project's PDK scripts were declined: no PDK items or menus.
  bool scripts_declined = false;
  /// The window's root cell is read-only (a declined layout, board
  /// M4-Script-Consent tile 6): File › Save… and Save as… are disabled.
  bool layout_read_only = false;
};

/// Magic's labels with runs of spaces collapsed ("Mirror   Up/Down" ->
/// "Mirror Up/Down").
[[nodiscard]] std::string collapse_spaces(std::string_view label);

/// The milestone that enables a wrapper command, for the items present but
/// disabled until a later milestone (none left: 3D Display is live since
/// M10); nullopt for the others.
[[nodiscard]] std::optional<std::string_view> later_milestone(std::string_view command);

/// True for the wrapper commands of capabilities removed from scope on
/// 2026-12-03 (Options > Netlist Window, `magic::specialopen netlist`,
/// Q-LEGACY-151): present but disabled, with a tooltip saying so.
[[nodiscard]] bool removed_from_scope(std::string_view command);

/// True for the wrapper commands that write the layout (File › Save…, Save as…).
[[nodiscard]] bool saves_layout(std::string_view command);

/// The bar for one layout window.
[[nodiscard]] MenuBarView menu_bar_view(const gui::WrapperMenuModel& wrapper, const script::MenuModel& pdk_menus,
                                        const pcell::ToolkitMenus& toolkit, const MenuBarInputs& inputs);

/// The bar of the session's layout window, the wrapper frame `.layout1`
/// (gui::adopt_wrapper): Magic's wrapper menus, the edits the PDK made
/// through the frame's WidgetInterceptor (ProjectInterpreter::menu_model),
/// the toolkit menus of every frame (the desktop has one layout window) and
/// the check items' values from the project interpreter.
[[nodiscard]] MenuBarView session_menu_bar(const editor::EditorState& editor, bool scripts_declined);

/// How an item reads in the bar: its label, with "  (PDK)" after a PDK item
/// inside one of Magic's menus (a toolkit menu is all PDK), and its
/// accelerator as display-only shortcut text (Raven's
/// Rmenu_item_set_shortcut_text since the v0.3.0 pin: shown, never bound,
/// so the key still reaches the canvas's own macros and text fields).
struct MenuBarRow {
  std::string label;
  std::string shortcut;  // empty: none

  friend bool operator==(const MenuBarRow&, const MenuBarRow&) = default;
};
[[nodiscard]] MenuBarRow menu_bar_row(const MenuBarMenu& menu, const MenuBarItem& item);

/// The script choosing `item` runs: a command item its command; a check
/// item first sets its variable to the toggled value (Tk's checkbutton
/// -variable), then runs its command.
[[nodiscard]] std::string menu_item_script(const MenuBarItem& item);

/// A signature of the view (rebuild the platform menus only when it changes).
[[nodiscard]] std::size_t menu_bar_signature(const MenuBarView& view);

/// One Diagnostics row per statement WidgetInterceptor skipped (board tile
/// 11): "▲ SCRIPT-PDK-004 skipped widget statement <file>:<line>", the
/// statement on the next line and, when it ran in a procedure, "in
/// <procedure> · evaluation continued" (without the leading `::`).
[[nodiscard]] std::string skipped_statement_row(const script::SkippedStatement& statement);

/// The status-bar message after a window opened with skipped statements:
/// "▲ 2 menu statements of mymenus.tcl were skipped"; empty for none.
[[nodiscard]] std::string skipped_statements_message(const std::vector<script::SkippedStatement>& statements);

// --- M10 plot/route (openspec/changes/m10-plot-route tasks 13.2, 13.3, SHELL) -----------

/// File > "Export Image…" (board PlotExport.dc.html tile 7; a native
/// addition: Magic's Print… item is commented out). Its script is not Tcl:
/// the window opens the Export Image dialog for it (plot_export_dialog).
inline constexpr std::string_view kExportImageLabel = "Export Image…";
inline constexpr std::string_view kExportImageScript = "hefesto::export_image";
/// Options > Maze Router (gui::wrapper_menus with the maze helper): its
/// command opens or closes the maze helper panel (maze_helper_panel).
inline constexpr std::string_view kMazeRouterCommand = "magic::mazehelper";

/// Adds File > "Export Image…" after Write GDS (at the end of File when
/// there is no Write GDS); no change when the bar has no File menu.
void add_export_image_item(MenuBarView& view);


// --- M13 tapeout (openspec/changes/m13-tapeout-sealring task 11.2, SHELL) ----------------

/// The Hefesto-native "Tapeout" menu (design D10): created by the first
/// tapeout item added, as the last of Hefesto's menus before the PDK divider
/// (after Digital and Agent; Q-TAPEOUT-304); the four tapeout changes add
/// their items through add_tapeout_menu_item.
inline constexpr std::string_view kTapeoutMenuTitle = "Tapeout";
/// Tapeout > "Seal Ring…": its script is not Tcl: the window opens the Seal
/// Ring dialog for it (sealring_dialog).
inline constexpr std::string_view kSealRingLabel = "Seal Ring…";
inline constexpr std::string_view kSealRingScript = "hefesto::sealring_dialog";

/// Appends `label` (running `script`) to the Tapeout menu, creating the menu
/// before the PDK divider when absent (and moving the divider past it); an
/// item already there is not repeated.
void add_tapeout_menu_item(MenuBarView& view, std::string_view label, std::string_view script);

}  // namespace hefesto::shell
