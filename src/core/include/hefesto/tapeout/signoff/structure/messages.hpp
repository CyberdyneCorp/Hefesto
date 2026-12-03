// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The message texts of the structural items (capability
// tapeout-signoff-checklist "Top-cell rules", "Cell-name legality and
// uniqueness", "Boundary and size", "Zero-area and off-grid geometry",
// "Density, fill and seal ring items"; openspec/changes/m13-tapeout-signoff
// design D5 "Messages"). One table per item; the texts the spec quotes are
// kept word for word and unit-tested. Coordinates are micrometres with three
// decimals.
//
// Owner: STRUCT (design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace hefesto::tapeout::signoff::structure::messages {

// top-cell (TAPEOUT-SIGNOFF-110)
inline constexpr std::string_view kNoTopCell = "No top-level structure found";
/// "Found <total> top-level structures: <names>", with " and <n> more" when
/// `names` lists fewer than `total` (the item's message cap).
[[nodiscard]] std::string several_top_cells(std::span<const std::string> names, std::size_t total);
[[nodiscard]] std::string undefined_structure(std::string_view name);  // TAPEOUT-SIGNOFF-107

// top-name (TAPEOUT-SIGNOFF-111 against the literal or pattern, -112
// against the file stem; the same text, as the Tiny Tapeout rule is the stem)
[[nodiscard]] std::string wrong_top_name(std::string_view expected, std::string_view got);

// units-origin (TAPEOUT-SIGNOFF-113, -114)
[[nodiscard]] std::string wrong_units(double user, double db);
inline constexpr std::string_view kNoUnits = "The input has no UNITS record";
[[nodiscard]] std::string origin_not_zero(double x_um, double y_um);
inline constexpr std::string_view kEmptyTop = "The top cell is empty";

// boundary (TAPEOUT-SIGNOFF-115, -116, -117)
inline constexpr std::string_view kShapesOutside = "Shapes outside project area";
inline constexpr std::string_view kBoundaryNotCovering = "Boundary layer doesn't cover project area";
[[nodiscard]] std::string no_boundary_rectangle(std::string_view layer, std::string_view top);

// cell-names (TAPEOUT-SIGNOFF-120 .. -124)
[[nodiscard]] std::string invalid_character(std::string_view name, char c);
[[nodiscard]] std::string name_too_long(std::string_view name, std::size_t limit);
[[nodiscard]] std::string duplicate_name(std::string_view name, std::uint32_t count);
[[nodiscard]] std::string case_collision(std::string_view a, std::string_view b);
[[nodiscard]] std::string missing_prefix(std::string_view name, std::string_view prefix);

// zero-area and off-grid (TAPEOUT-SIGNOFF-130 .. -132, -103)
[[nodiscard]] std::string zero_area(std::string_view element, std::string_view cell, std::string_view layer,
                                    double x_um, double y_um);
[[nodiscard]] std::string off_grid(std::string_view cell, std::string_view layer, double x_um, double y_um,
                                   double grid_nm);
[[nodiscard]] std::string more_offenders(std::uint64_t unlisted, std::uint64_t listed);

// fill and seal ring (TAPEOUT-SIGNOFF-140 .. -143)
[[nodiscard]] std::string no_fill_cell(std::string_view top);
inline constexpr std::string_view kFillFreshnessUnknown =
    "Fill freshness is unknown: no fill provider in this build";
[[nodiscard]] std::string fill_found(std::string_view cell);
[[nodiscard]] std::string no_seal_ring(std::string_view top);
[[nodiscard]] std::string seal_ring_cell(std::string_view cell);
[[nodiscard]] std::string seal_ring_marker(std::string_view cell, std::string_view layer);

/// "<layer>/<type>".
[[nodiscard]] std::string layer_text(std::uint64_t layer, std::uint64_t type);
/// `v` with three decimals ("%.3f").
[[nodiscard]] std::string micrometres(double v);

}  // namespace hefesto::tapeout::signoff::structure::messages
