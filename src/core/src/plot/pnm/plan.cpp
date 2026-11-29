// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The strip plan and the antialiasing kernel of the PNM writer (capability
// plot-output "PNM rasterisation and file format", "Plot output safety and
// limits"; m10-plot-route design D9, D18). Magic's arithmetic, with three
// fixes in both magic-compat settings (Q-MISC-49):
//   - memory sizes are 64-bit (Magic's `PlotPNMmaxmem * 1024` overflows an
//     int from 2 GiB);
//   - the forced downsampling stops at 2^15 (Magic shifts past the width of
//     an int) and a plot that still does not fit is refused;
//   - a strip always advances by at least one output row and one unit, so
//     it holds at least 2 * scale_over_2 + 1 rows (Magic loops forever when
//     the antialiasing halo is larger than the strip memory allows, because
//     its row count becomes negative), and may exceed pnmmaxmem by that
//     halo;
// and the image is at most 65 535 pixels on a side.
//
// Ported from Magic VLSI 8.3.694 plot/plotPNM.c (PlotPNM), Copyright (C)
// 2000 Cornell University and (C) 2004 MultiGiG, Inc. (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: PNM.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

#include "plot/pnm/raster.hpp"

namespace hefesto::plot::pnm_detail {

namespace {

/// sizeof(pnmcolor): one RGB pixel.
constexpr float kPixelSize = 3.0F;

/// A float Magic assigns to an int, truncated (64-bit here; the values the
/// plan converts are bounded by the image-size check before they grow).
std::int64_t truncate(float value) noexcept {
  constexpr float kLimit = 9.0e18F;
  if (!(value < kLimit) || !(value > -kLimit)) {
    return value > 0 ? std::numeric_limits<std::int64_t>::max() : std::numeric_limits<std::int64_t>::min();
  }
  return static_cast<std::int64_t>(value);
}

/// (3 * scale + 2 * scale_over_2) * PIXELSZ * tile_xsize, as Magic computes
/// it (float).
float raster_bytes(const Scale& s, std::int64_t tile_xsize) noexcept {
  return (3.0F * s.scale + static_cast<float>(2 * s.over_2)) * kPixelSize * static_cast<float>(tile_xsize);
}

/// The forced-downsampling loop: k grows while the strip of 3 * scale rows
/// does not fit in `maxmem_kb`. False when 2^15 is not enough.
bool choose_downsample(Plan& plan, std::int64_t maxmem_kb) noexcept {
  const auto memory = static_cast<float>(maxmem_kb * 1024);
  const float need = raster_bytes(plan.s, plan.tile_xsize);
  int k = plan.requested_downsample;
  while (memory < need / static_cast<float>(std::int64_t{1} << (k * 2))) {
    if (k == kMaxDownsample) {
      return false;
    }
    ++k;
  }
  plan.downsample = k;
  // Q-MISC-47 (replicate): Magic's formula, in 64-bit instead of int.
  const std::int64_t kb = truncate(1023.0F + need / 1024.0F);
  plan.required_kb = kb / (std::int64_t{1} << (plan.requested_downsample * 2));
  return true;
}

/// tile_ysize, tile_ydelta and y_pixels (the strip height and advance).
void choose_strip(Plan& plan, std::int64_t maxmem_kb, std::int64_t bb_height) noexcept {
  const float scale = plan.s.scale;
  const std::int64_t halo = 2 * static_cast<std::int64_t>(plan.s.over_2);
  plan.tile_ysize = maxmem_kb * 1024 / (3 * plan.tile_xsize);
  plan.tile_ydelta = plan.tile_ysize - halo;
  plan.y_pixels = truncate(static_cast<float>(plan.tile_ydelta) / scale);
  // Magic only replaces 0; a negative count (halo taller than the strip)
  // makes it loop forever (Q-MISC-49): every strip advances one row.
  plan.y_pixels = std::max<std::int64_t>(plan.y_pixels, 1);
  if (static_cast<float>(plan.y_pixels) * scale != static_cast<float>(plan.tile_ydelta)) {
    plan.tile_ydelta = truncate(scale * static_cast<float>(plan.y_pixels));
    plan.tile_ysize = plan.tile_ydelta + halo;
  }
  // A strip of at least 2 * scale_over_2 + 1 rows (Q-MISC-49): below one
  // unit per output row (scale < 1) the step is raised to the fewest output
  // rows that cover one unit. The image-size check bounds scale from below
  // (scale >= 1 / 65535), so this loop is short.
  while (plan.tile_ydelta < 1) {
    ++plan.y_pixels;
    plan.tile_ydelta = truncate(scale * static_cast<float>(plan.y_pixels));
    plan.tile_ysize = plan.tile_ydelta + halo;
  }
  if (plan.tile_ysize > bb_height + halo) {  // the whole plot fits in one strip
    plan.tile_ysize = bb_height + halo;
    plan.tile_ydelta = bb_height;
    plan.y_pixels = truncate(static_cast<float>(bb_height) / scale);
  }
}

}  // namespace

Scale pnm_scale(std::int64_t bb_width, int width) noexcept {
  Scale s;
  s.scale = static_cast<float>(bb_width) / static_cast<float>(width);
  const auto invscale = static_cast<float>(1.0 / static_cast<double>(s.scale));
  s.scale = static_cast<float>(1.0 / static_cast<double>(invscale));
  const auto inv = static_cast<double>(invscale);
  if (s.scale > 2.0F || inv != std::ceil(inv)) {
    s.over_2 = static_cast<int>(std::ceil(static_cast<double>(s.scale) / 2.0));
  }
  return s;
}

Plan make_plan(const db::Rect& bb, int width, std::int64_t maxmem_kb, int downsample) noexcept {
  Plan plan;
  plan.requested_downsample = downsample;
  plan.downsample = downsample;
  plan.s = pnm_scale(bb.width(), width);
  plan.im_x = truncate(static_cast<float>(bb.width()) / plan.s.scale);
  plan.im_y = truncate(static_cast<float>(bb.height()) / plan.s.scale);
  if (plan.im_x > kMaxImageSide || plan.im_y > kMaxImageSide) {
    plan.error = PlanError::too_large;
    return plan;
  }
  plan.tile_xsize = bb.width() + 2 * static_cast<std::int64_t>(plan.s.over_2);
  if (downsample > kMaxDownsample || !choose_downsample(plan, maxmem_kb)) {
    plan.error = PlanError::downsample_cap;
    return plan;
  }
  choose_strip(plan, maxmem_kb, bb.height());
  plan.ds_xsize = plan.tile_xsize >> plan.downsample;
  plan.ds_ysize = plan.tile_ysize >> plan.downsample;
  plan.ds_over_2 = plan.s.over_2 >> plan.downsample;
  return plan;
}

Kernel make_kernel(const Plan& plan) {
  Kernel kernel;
  const int d = plan.ds_over_2;
  kernel.step.resize(static_cast<std::size_t>(2 * d));
  const float scaledown = plan.s.scale / static_cast<float>(2 * (1 << plan.downsample));
  for (int x = -d; x < d; ++x) {
    const float step = static_cast<float>(std::abs(x)) / scaledown * static_cast<float>(kKernelSize);
    // Magic truncates to int, then caps at LANCZOS_KERNEL_SIZE - 1.
    kernel.step[static_cast<std::size_t>(d + x)] =
        step >= static_cast<float>(kKernelSize) ? kKernelSize - 1 : static_cast<int>(step);
  }
  const auto lk = lanczos_table();
  for (std::size_t x = 0; x < kernel.step.size(); ++x) {
    for (std::size_t y = 0; y < kernel.step.size(); ++y) {
      kernel.normal += lk[static_cast<std::size_t>(kernel.step[x])] * lk[static_cast<std::size_t>(kernel.step[y])];
    }
  }
  return kernel;
}

}  // namespace hefesto::plot::pnm_detail
