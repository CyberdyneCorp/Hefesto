// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The xschem-style default key bindings of the desktop schematic editor and
// their rebinding (capability schematic-editing "Desktop and touch
// interaction", Q-SCHEM-24 `Resolution: platform`: desktop bindings stay
// xschem-style by default and rebindable; hefesto-input-and-touch;
// openspec/changes/m8-schematic design D15).
//
// The binding set is the macro table `schematic` of the editor's
// ui::MacroTables (EditorState::macros; SchematicKeyMap::attach), so the
// key-binding sheet (key_bindings_sheet.hpp) edits it unchanged: its
// `macro schematic KEY "TEXT"` lines run through the core's `macro`
// command, whose `schematic` client selects this table (M8 round 6), and
// Reset table restores the defaults below. A map not attached to an editor
// keeps a table of its own (tests).
//
// A binding's text is either an editor action (one word of
// kSchematicActions: an interactive tool or a panel the editor opens) or a
// command line issued through the window's CommandSink (`schematic rotate`).
// The defaults are the keys the spec names: w wire, m move, c copy,
// R rotate, F flip, e descend, Ctrl+e ascend, q edit properties,
// k highlight, u undo, U redo, Insert place symbol, n netlist; Delete
// deletes the selection (Hefesto addition, reported).
//
// Raven-free and unit-tested in tests/unit/shell/schematic_bindings_test.cpp.
// Owner: SHELL (openspec/changes/m8-schematic design D3, D15; task 13.2).

#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/shell/screen_models.hpp"
#include "hefesto/ui/input.hpp"
#include "hefesto/ui/macros.hpp"

namespace hefesto::shell {

/// The binding table's name in the key-binding sheet.
inline constexpr std::string_view kSchematicTable = "schematic";

/// The editor actions a binding may name instead of a command line.
inline constexpr std::array<std::string_view, 6> kSchematicActions{"wire",       "move",  "copy",
                                                                   "properties", "place", "descend"};

struct DefaultBinding {
  std::string_view key;   // a macro key name ("w", "R", "Control_e", "Insert")
  std::string_view text;  // the action or command line
  std::string_view help;  // shown in the sheet
};

/// The xschem-style defaults, in the sheet's order.
[[nodiscard]] const std::vector<DefaultBinding>& schematic_default_bindings();

/// Defines the defaults in the `schematic` table of `tables` (replacing
/// what the table binds to those keys).
void install_schematic_defaults(::hefesto::ui::MacroTables& tables);

/// What a key press does in the schematic canvas.
struct BoundAction {
  std::string action;  // one of kSchematicActions, or empty
  std::string line;    // the command line to issue, or empty
};

class SchematicKeyMap {
 public:
  /// A table of its own, with the defaults.
  SchematicKeyMap();
  SchematicKeyMap(const SchematicKeyMap&) = delete;
  SchematicKeyMap& operator=(const SchematicKeyMap&) = delete;
  ~SchematicKeyMap() = default;

  /// Reads the bindings from `tables` (the editor's macro tables, which the
  /// core's `macro schematic ...` edits) from now on; adds each default
  /// whose key the `schematic` table does not bind yet (a binding a startup
  /// file made stays). `tables` must outlive the map.
  void attach(::hefesto::ui::MacroTables& tables);

  [[nodiscard]] const ::hefesto::ui::MacroTables& tables() const noexcept { return *tables_; }

  /// The binding of `key`; nullopt when the table does not bind it.
  [[nodiscard]] std::optional<BoundAction> lookup(const ::hefesto::ui::Key& key) const;
  /// The binding of a key event (`macos`: Command and Option are Meta).
  [[nodiscard]] std::optional<BoundAction> lookup(const ::hefesto::ui::KeyEvent& event, bool macos) const;

  /// The sheet's Reset table for `schematic`: the lines that restore the defaults.
  [[nodiscard]] std::vector<std::string> reset_commands() const;

 private:
  ::hefesto::ui::MacroTables own_;
  ::hefesto::ui::MacroTables* tables_ = &own_;
};

// --- the key-binding sheet opened from the Schematic tab ------------------------------------

/// The tables of the key-binding sheet's chooser, the one it opens on first
/// (M8 round 9, task 13.2): the `schematic` table while the Schematic tab is
/// shown (its keys answer the schematic canvas), otherwise the current
/// tool's table (`tool`; "box" when empty). The others keep Magic's order.
[[nodiscard]] std::vector<KeyBindingTable> key_sheet_tables(const ::hefesto::ui::MacroTables& macros,
                                                            bool schematic_tab, std::string_view tool);

/// Where the key-binding sheet goes and how tall its list is (M8 round 9):
/// the card is centred across the window below the top bar, at most
/// kKeySheetWidth x kKeySheetHeight and never taller than the window leaves;
/// the bindings list gets what the fixed rows (kKeySheetChrome) leave. The
/// round-8 sheet sat over the layout canvas, which the 1024 x 642 macOS
/// runner screen (console shown) left about 190 px tall: the list got none.
struct KeySheetLayout {
  float width = 0.0F;
  float height = 0.0F;
  float right = 0.0F;  // from the window's right edge (Raven's top-right placement)
  float top = 0.0F;
  float list_height = 0.0F;
  bool fits = false;  // a list of at least kKeySheetMinList fits
};
inline constexpr float kKeySheetWidth = 640.0F;
inline constexpr float kKeySheetHeight = 460.0F;
inline constexpr float kKeySheetTop = 56.0F;       // below the 48 px top bar
inline constexpr float kKeySheetMargin = 16.0F;    // to the window's other edges
inline constexpr float kKeySheetChrome = 244.0F;   // title, table row, row buttons, edit row, warning, padding
inline constexpr float kKeySheetMinList = 120.0F;  // the header and four rows
[[nodiscard]] KeySheetLayout key_sheet_layout(float window_width, float window_height) noexcept;

}  // namespace hefesto::shell
