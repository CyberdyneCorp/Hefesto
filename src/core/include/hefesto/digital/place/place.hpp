// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Placing block instances and the placement halo (capability
// digital-flow-mixed-signal "Placing block instances", "Placement halo and
// keep-out"; design D4, D7). The transform puts the lower-left corner of the
// transformed block bounding box on the position, as def-read "Component
// placement transform" defines it; the position is an exact decimal in
// microns checked against the manufacturing grid (DIGITAL-PLACE-001 names the
// nearest positions below and above). Default instance names are
// `u_<block>`, then `u_<block>_<n>` with the lowest free n. MACROS
// orientations accept R0, MY, R90, MXR90, R180, MX, R270 and MYR90 as N, FN,
// W, FW, S, FS, E and FE. halo_findings reports parent routing-layer paint
// inside an instance's halo that is not connected to a block port
// (DIGITAL-PLACE-003, through hook H5).
//
// Owner: PLACE.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/db/transform.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/db/cell.hpp"

namespace hefesto::db {
class CellDef;
}
namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital {

enum class DefOrientation : std::uint8_t { n, s, e, w, fn, fs, fe, fw };

/// A position in microns, kept as the decimal text the user typed.
struct DecimalPoint {
  std::string x;
  std::string y;
};

/// The grids a placement is checked and converted with.
struct PlacementGrid {
  std::int64_t manufacturing_nm = 1;  // the PDK's manufacturing grid
  /// Nanometres per internal unit as a fraction (num / den).
  std::int64_t nm_per_unit_num = 1;
  std::int64_t nm_per_unit_den = 1;
};

/// One halo finding: the parent paint inside the halo.
struct Finding {
  std::string instance;
  db::Rect area;
  diag::Diagnostic diagnostic;
};

[[nodiscard]] std::optional<DefOrientation> parse_def_orientation(std::string_view text) noexcept;
[[nodiscard]] std::optional<DefOrientation> orientation_from_macros(std::string_view text) noexcept;
[[nodiscard]] std::string_view orientation_name(DefOrientation o) noexcept;

[[nodiscard]] diag::Outcome<db::Transform> placement_transform(const db::Rect& bbox, const DecimalPoint& um,
                                                               DefOrientation orientation,
                                                               const PlacementGrid& grid);
[[nodiscard]] std::string default_instance_name(const db::CellDef& parent, std::string_view block);
[[nodiscard]] std::vector<Finding> halo_findings(const editor::EditorState& editor, const db::CellDef& parent);

// --- PLACE additions (round 1) ------------------------------------------------

/// The block name of a block's top cell (its HEFESTO_BLOCK value), or
/// nullopt for any other cell.
[[nodiscard]] std::optional<std::string> block_name_of(const db::CellDef& def);

/// The grids of `editor`: the manufacturing grid is the current cifoutput
/// style's `gridlimit` taken as nanometres, as the open PDKs' nanometre
/// styles write it (1 nm without one; no Q-row fixes the source, so this is
/// a proposed Q-DIGITAL row), the internal unit the style's scale (nm per
/// unit = 10 * scalefactor / expander; 10 nm without a style).
[[nodiscard]] PlacementGrid placement_grid(const editor::EditorState& editor);

/// A non-negative decimal length in microns in internal units of `grid`,
/// rounded up to a whole unit (the halo). DIGITAL-PLACE-001 when the text
/// is not such a decimal.
[[nodiscard]] diag::Outcome<db::Coord> length_to_internal(std::string_view um, const PlacementGrid& grid);

/// One placement of a LibreLane MACROS entry's `instances` (the parsed form
/// of import's MacroInstance; a distinct name, as both are in this namespace).
struct MacroPlacement {
  std::string name;
  DecimalPoint location;    // microns
  std::string orientation;  // DEF name or R0/MY/R90/MXR90/R180/MX/R270/MYR90
};

/// `block place`: places `block` in `parent` at `um` with `orientation`
/// under `name` (default_instance_name when nullopt). DIGITAL-PLACE-001 for
/// an off-grid position, DB-USE-002 for a taken name; nothing changes on
/// error. Recorded in the command's undo step.
[[nodiscard]] diag::Outcome<db::CellUse*> place_block(editor::EditorState& editor, db::CellDef& parent,
                                                      db::CellDef& block, const DecimalPoint& um,
                                                      DefOrientation orientation,
                                                      const std::optional<std::string>& name);

/// The MACROS `instances` of `block` placed in `parent`, in order;
/// DIGITAL-PLACE-002 for an unknown orientation. Stops at the first error
/// (instances placed before it stay, in the same undo step).
[[nodiscard]] diag::Outcome<std::vector<db::CellUse*>> place_macro_instances(editor::EditorState& editor,
                                                                             db::CellDef& parent,
                                                                             db::CellDef& block,
                                                                             const std::vector<MacroPlacement>& list);

/// The halo of block `block` from its manifest ("0" when the block is not
/// in the store).
[[nodiscard]] std::string block_halo(editor::EditorState& editor, std::string_view block);
/// `block halo <name> <microns>`: validates the decimal (non-negative) and
/// stores it as the manifest's `halo`, rewriting `block.json` when the
/// block has a folder.
[[nodiscard]] diag::Status set_block_halo(editor::EditorState& editor, std::string_view block, std::string_view um);

/// One instance's halo for the canvas overlay (the overlay registration is
/// the shell's, canvas_overlay.cpp): the block box and the outline grown by
/// the halo, parent coordinates. Instances with a zero halo are left out.
struct HaloOutline {
  std::string instance;
  db::Rect box;
  db::Rect outline;

  friend bool operator==(const HaloOutline&, const HaloOutline&) = default;
};
[[nodiscard]] std::vector<HaloOutline> halo_outlines(const editor::EditorState& editor, const db::CellDef& parent);

/// Registers the digital explainer of read-only block cells (hook H3,
/// DIGITAL-BLOCK-008) and the halo provider of the DRC results (hook H5,
/// DIGITAL-PLACE-003). Idempotent; called when the `block` command is
/// registered.
void install_place_hooks();

}  // namespace hefesto::digital
