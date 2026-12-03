// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The structural items of the sign-off checklist on the structure table
// (capability tapeout-signoff-checklist "Top-cell rules", "Cell-name
// legality and uniqueness", "Boundary and size", "Zero-area and off-grid
// geometry", "Density, fill and seal ring items", "Results from other
// capabilities"; openspec/changes/m13-tapeout-signoff design D5, D6, D9,
// Q-TAPEOUT-42, Q-TAPEOUT-58, Q-TAPEOUT-60, Q-TAPEOUT-64).
//
// One check_<item> per item, a pure function of the table built from the
// submitted file, the profile and the few run inputs the table does not
// hold (StructureInputs). Each returns an ItemResult with its id, result,
// messages and markers; the run (run/) fills title, category, severity and
// waivable from the profile's ItemSpec. Behaviour is native: the same in
// both magic-compat modes.
//
// - top-cell: exactly one top structure; zero or several fail, listing them.
// - top-name: the profile's literal name or glob pattern, and the file stem
//   when required; no top rule is `not-applicable`.
// - units-origin: UNITS 0.001 / 1e-9 and the top box's lower-left corner at
//   (0, 0), each only when the profile requires it.
// - boundary: the top box equals the die area in integer nm; the two spec
//   messages; a rectangle on the boundary layer equal to the die area.
// - cell-names: '#' and '/', the classic length limit, duplicate STRNAME
//   (errors); case-only collisions of different content and the prefix rule
//   with PDK library cells exempt (warnings).
// - zero-area, off-grid: the table's offender lists, at most 100 000 each
//   listed as messages and markers, the rest counted.
// - fill, seal-ring: the record-based presence fallbacks of Q-TAPEOUT-64.
//
// Owner: STRUCT (design D3).

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/structure/die_area.hpp"
#include "hefesto/tapeout/signoff/structure/table.hpp"

namespace hefesto::tapeout::signoff::structure {

/// Run inputs the table does not hold.
struct StructureInputs {
  std::string file_stem;                      // input file name without .gz and extension
  std::optional<std::string> slot;            // RunRequest::slot
  std::vector<std::string> pdk_libraries;     // libs.ref/* of the pinned variant (pdk::manager)
  std::optional<LayerPair> boundary_layer;    // resolved by the caller; else boundary_layer_for()
};

/// The stem of a file name: "dir/top.gds.gz" -> "top".
[[nodiscard]] std::string file_stem(std::string_view path);

/// The built-in manufacturing grid of a PDK family (5 nm for sky130,
/// gf180mcu, ihp-sg13g2 and sg13cmos5l; Q-TAPEOUT-60 stub until the LAYERS
/// grid table lands); nullopt for any other family.
[[nodiscard]] std::optional<double> builtin_grid_nm(std::string_view family) noexcept;
/// The grid the off-grid item uses: the profile's, else the built-in one.
[[nodiscard]] std::optional<double> grid_nm_for(const ChecklistProfile& profile) noexcept;

/// "<layer>/<datatype>" as a pair; nullopt for any other text.
[[nodiscard]] std::optional<LayerPair> parse_layer_pair(std::string_view text) noexcept;
/// The profile's boundary layer: `inputs.boundary_layer`, else a
/// "layer/datatype" text, else the built-in names (`prBoundary.boundary`
/// 235/4 on sky130, 189/4 on IHP; `PR_bndry` 0/0 on gf180mcu).
[[nodiscard]] std::optional<LayerPair> boundary_layer_for(const ChecklistProfile& profile,
                                                          const StructureInputs& inputs);

/// The die area of the profile for `inputs.slot` (a fixed slot, or the
/// wafer.space generator); nullopt when the profile defines none.
/// TAPEOUT-SIGNOFF-118 when the slot is not one the profile defines.
[[nodiscard]] diag::Outcome<std::optional<DieArea>> die_area_for(const ChecklistProfile& profile,
                                                                 const StructureInputs& inputs);

/// The TableOptions the structural items need for `profile`: the grid and
/// the boundary layer's rectangles.
[[nodiscard]] TableOptions table_options_for(const ChecklistProfile& profile, const StructureInputs& inputs = {});

/// True when `name` matches the glob `pattern` (`*` and `?`).
[[nodiscard]] bool glob_match(std::string_view pattern, std::string_view name) noexcept;

/// The seal ring recipe top cells of tapeout-seal-ring "Seal ring
/// recognition" (Q-TAPEOUT-42): sky130, IHP and the gf180mcu reference's
/// top cell. The gf180mcu name is the one m13-tapeout-sealring's recipe
/// uses ("sealring") until its golden task records the reference script's
/// name; keep the two in step.
inline constexpr std::string_view kSealRingCells[] = {"advSeal_6um_gen", "sealring_complete", "sealring"};
/// GUARD_RING_MK of gf180mcu.
inline constexpr LayerPair kGf180SealMarker{167, 5};

[[nodiscard]] ItemResult check_top_cell(const StructureTable& table, const ChecklistProfile& profile);
[[nodiscard]] ItemResult check_top_name(const StructureTable& table, const ChecklistProfile& profile,
                                        const StructureInputs& inputs);
[[nodiscard]] ItemResult check_units_origin(const StructureTable& table, const ChecklistProfile& profile);
[[nodiscard]] ItemResult check_boundary(const StructureTable& table, const ChecklistProfile& profile,
                                        const StructureInputs& inputs);
[[nodiscard]] ItemResult check_cell_names(const StructureTable& table, const ChecklistProfile& profile,
                                          const StructureInputs& inputs);
[[nodiscard]] ItemResult check_zero_area(const StructureTable& table, const ChecklistProfile& profile);
[[nodiscard]] ItemResult check_off_grid(const StructureTable& table, const ChecklistProfile& profile);
[[nodiscard]] ItemResult check_fill_presence(const StructureTable& table, const ChecklistProfile& profile);
[[nodiscard]] ItemResult check_seal_ring_presence(const StructureTable& table, const ChecklistProfile& profile);

}  // namespace hefesto::tapeout::signoff::structure
