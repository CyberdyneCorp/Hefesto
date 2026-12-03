// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Die areas and the wafer.space slot formula (see
// hefesto/tapeout/signoff/structure/die_area.hpp).
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5).

#include "hefesto/tapeout/signoff/structure/die_area.hpp"

#include <array>
#include <cmath>

namespace hefesto::tapeout::signoff::structure {

namespace {

constexpr std::int64_t kUserDieWidthNm = (3880 + 2 * 26) * 1000;   // 3932 um
constexpr std::int64_t kUserDieHeightNm = (5070 + 2 * 26) * 1000;  // 5122 um
constexpr std::int64_t kSawStreetNm = 60 * 1000;

struct Slot {
  std::string_view name;
  std::int64_t div_x;
  std::int64_t div_y;
};

constexpr std::array<Slot, 4> kSlots{{{"1x1", 1, 1}, {"0p5x1", 2, 1}, {"1x0p5", 1, 2}, {"0p5x0p5", 2, 2}}};

constexpr std::int64_t slot_size(std::int64_t die, std::int64_t div) {
  return (die - (div - 1) * kSawStreetNm) / div;
}

}  // namespace

std::optional<std::int64_t> truncate_to_nm(double um) noexcept {
  const double nm = um * 1000.0;
  if (!std::isfinite(nm) || std::fabs(nm) >= 9.0e18) {
    return std::nullopt;
  }
  return static_cast<std::int64_t>(nm);  // truncation toward zero, as int(um * 1000)
}

std::optional<DieArea> die_area_um(double width_um, double height_um) noexcept {
  const auto w = truncate_to_nm(width_um);
  const auto h = truncate_to_nm(height_um);
  if (!w || !h) {
    return std::nullopt;
  }
  return DieArea{*w, *h};
}

std::optional<DieArea> waferspace_slot(std::string_view slot) noexcept {
  for (const Slot& s : kSlots) {
    if (s.name == slot) {
      return DieArea{slot_size(kUserDieWidthNm, s.div_x), slot_size(kUserDieHeightNm, s.div_y)};
    }
  }
  return std::nullopt;
}

}  // namespace hefesto::tapeout::signoff::structure
