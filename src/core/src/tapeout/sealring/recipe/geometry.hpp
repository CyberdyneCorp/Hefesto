// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to tapeout/sealring: the recipes' size arithmetic shared by
// validation and the preview (design D5-D7).
//
// ihp-sg13g2 (IHP-Open-PDK 5e6d592e generate_seal.py, sealring_side.tcl,
// sealring_corner.tcl), in internal units of 5 nm (magic::u2i divides by
// the cif output scale, 0.005 µm):
//   separation = u2i(10.8 + 2E);  iwidth = u2i(W) + separation
//   the corners are placed with their lower-left at 0, iwidth - 1360 and
//   span 5640 (FIXED_BBOX -1440 -1440 4200 4200), so the ring's outer edge
//   is iwidth + 4280 and its band, a side cell's FIXED_BBOX height, 2140.
//
// Owner: RECIPE.

#pragma once

#include <cstdint>

#include "hefesto/tapeout/sealring/recipe/recipe.hpp"

namespace hefesto::tapeout::sealring {

inline constexpr std::int64_t kIhpUnitMicro = 5000;      // 10^-6 µm per internal unit
inline constexpr std::int64_t kIhpCornerSpan = 5640;
inline constexpr std::int64_t kIhpBand = 2140;
inline constexpr std::int64_t kIhpOuterExtra = 4280;     // corner position offset 1360 + span 5640 - 2*1360
inline constexpr std::int64_t kIhpMinInner = 7001;       // iwidth - 7000 > 0; iwidth + 4280 >= 2 * 5640
inline constexpr std::int64_t kSky130CornerUnits = 2099; // sr_polygon00015: the chamfered corner, magscale 1 2
inline constexpr std::int64_t kSky130SlotPitchNm = 25000;

/// The ring's outer side for a chip side (or the side itself with `outer`).
[[nodiscard]] Decimal outer_side(const Recipe& recipe, const RingRequest& request, const Decimal& side);

/// magic::u2i of ihp-sg13g2 (Tcl round: half away from zero).
[[nodiscard]] std::int64_t ihp_u2i(double microns);
/// u2i(10.8 + 2E).
[[nodiscard]] std::int64_t ihp_separation_units(const Decimal& separation);
/// iwidth (or iheight): u2i(side) + separation.
[[nodiscard]] std::int64_t ihp_inner_units(const Decimal& side, const Decimal& separation);

}  // namespace hefesto::tapeout::sealring
