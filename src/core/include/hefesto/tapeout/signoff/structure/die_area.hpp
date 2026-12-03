// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Die areas of the boundary item (capability tapeout-signoff-checklist
// "Boundary and size"; openspec/changes/m13-tapeout-signoff design D5).
//
// A die area is compared in integer nanometres, truncating um * 1000
// (tt precheck/precheck.py:192-237). The wafer.space slot size is
// slot = (die - (div - 1) * 60 um) / div on the user die
// (3880 + 2 * 26) um x (5070 + 2 * 26) um, with the divisors (1,1), (2,1),
// (1,2) and (2,2) for the slots `1x1`, `0p5x1`, `1x0p5` and `0p5x0p5`
// (ws-precheck scripts/klayout/check_size.py:8-16).
//
// Owner: STRUCT (design D3).

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace hefesto::tapeout::signoff::structure {

/// A die area in integer nanometres, its lower-left corner at (0, 0).
struct DieArea {
  std::int64_t width_nm = 0;
  std::int64_t height_nm = 0;

  friend bool operator==(const DieArea&, const DieArea&) = default;
};

/// `um` micrometres in integer nanometres, truncating um * 1000 (a
/// non-finite or out-of-range value gives nullopt).
[[nodiscard]] std::optional<std::int64_t> truncate_to_nm(double um) noexcept;

/// The die area of a profile given in micrometres.
[[nodiscard]] std::optional<DieArea> die_area_um(double width_um, double height_um) noexcept;

/// The wafer.space slot area for `1x1`, `0p5x1`, `1x0p5` or `0p5x0p5`;
/// nullopt for any other slot name.
[[nodiscard]] std::optional<DieArea> waferspace_slot(std::string_view slot) noexcept;

}  // namespace hefesto::tapeout::signoff::structure
