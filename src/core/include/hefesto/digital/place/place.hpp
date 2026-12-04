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

}  // namespace hefesto::digital
