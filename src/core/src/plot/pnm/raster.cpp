// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The raster strip of the PNM writer: tile painting and rendering
// (capability plot-output "PNM rasterisation and file format"; m10-plot-route
// design D9). Pixels are blended with PNMColorBlend in the order the tiles
// arrive; split tiles fill the pixels the triangle inequality of the split
// selects, in Magic's row and column order; output pixels sample the strip
// directly or through the Lanczos kernel with Magic's float accumulation
// order. Reads Magic makes outside its buffer (undefined there) read the
// background here, in both magic-compat settings; reads inside the buffer,
// even past the end of a row, read what Magic reads.
//
// Ported from Magic VLSI 8.3.694 plot/plotPNM.c (pnmTile, pnmRenderRegion,
// PNMColorBlend), Copyright (C) 2000 Cornell University and (C) 2004
// MultiGiG, Inc. (see THIRD_PARTY_NOTICES.md).
//
// Owner: PNM.

#include <algorithm>

#include "plot/pnm/raster.hpp"
#include "plot/tech/reader.hpp"

namespace hefesto::plot::pnm_detail {

Raster::Raster(const Plan& plan, std::uint8_t background)
    : xsize_(std::max<std::int64_t>(plan.ds_xsize, 0)),
      ysize_(std::max<std::int64_t>(plan.ds_ysize, 0)),
      tile_xsize_(plan.tile_xsize),
      tile_ysize_(plan.tile_ysize),
      shift_(plan.downsample),
      background_{background, background, background},
      pixels_(static_cast<std::size_t>(xsize_ * ysize_), background_) {}

void Raster::reset(std::int64_t xshift, std::int64_t yshift) {
  xshift_ = xshift;
  yshift_ = yshift;
  std::fill(pixels_.begin(), pixels_.end(), background_);
}

Rgb Raster::at(std::int64_t index) const noexcept {
  if (index < 0 || index >= static_cast<std::int64_t>(pixels_.size())) {
    return background_;
  }
  return pixels_[static_cast<std::size_t>(index)];
}

void Raster::blend_at(std::int64_t x, std::int64_t y, Rgb color) noexcept {
  if (x < 0 || y < 0 || x >= xsize_ || y >= ysize_) {
    return;  // never reached for clipped tiles; Magic would write outside rtile
  }
  Rgb& pixel = pixels_[static_cast<std::size_t>(x + xsize_ * y)];
  pixel = detail::blend(pixel, color);
}

bool Raster::paint_rect(const db::Rect& r, Rgb color) {
  std::int64_t x = r.x0 - xshift_;
  std::int64_t y = r.y0 - yshift_;
  if (x < 0 || y < 0 || x >= tile_xsize_ || y >= tile_ysize_) {
    return false;  // Magic stops the search (cannot happen after the clip)
  }
  x >>= shift_;
  y >>= shift_;
  const std::int64_t dx = r.width() >> shift_;
  const std::int64_t dy = r.height() >> shift_;
  for (std::int64_t row = 0; row < dy; ++row) {
    for (std::int64_t col = 0; col < dx; ++col) {
      blend_at(x + col, y + row, color);
    }
  }
  return true;
}

void Raster::fill_triangle_row(std::int64_t y, std::int64_t height, Rgb color) {
  // `height` is (ury - y) top down, (y - lly) bottom up. Magic tests the
  // clip before the triangle, so starting the loop at the clip edge visits
  // the same pixels. Products are 64-bit (Magic's int products overflow on
  // very large tiles).
  const Triangle& t = tri_;
  if (t.from_right) {
    // Top down starts at urx - 1, bottom up at urx (Magic's two loops).
    const std::int64_t first = std::min(t.top_down ? t.urx - 1 : t.urx, t.cx1 - 1);
    for (std::int64_t x = first; x >= std::max(t.llx, t.cx0); --x) {
      if ((t.urx - x) * t.dy > height * t.dx) {
        break;
      }
      blend_at(x, y, color);
    }
    return;
  }
  for (std::int64_t x = std::max(t.llx, t.cx0); x < std::min(t.urx, t.cx1); ++x) {
    if ((x - t.llx) * t.dy > height * t.dx) {
      break;
    }
    blend_at(x, y, color);
  }
}

void Raster::paint_triangle(const db::Rect& r, db::TriangleSide side, const db::Rect& clip, Rgb color) {
  Triangle& t = tri_;
  t.llx = (r.x0 - xshift_) >> shift_;
  t.lly = (r.y0 - yshift_) >> shift_;
  t.dx = r.width() >> shift_;
  t.dy = r.height() >> shift_;
  t.urx = t.llx + t.dx;
  t.ury = t.lly + t.dy;
  t.cx0 = (clip.x0 - xshift_) >> shift_;
  t.cx1 = (clip.x1 - xshift_) >> shift_;
  t.cy0 = (clip.y0 - yshift_) >> shift_;
  t.cy1 = (clip.y1 - yshift_) >> shift_;
  t.from_right = side.right_side;
  // ((newdinfo & TT_SIDE) >> 1) != (newdinfo & TT_DIRECTION): top down.
  t.top_down = side.right_side != (side.diagonal == db::Diagonal::nw_se);
  if (t.top_down) {
    for (std::int64_t y = std::min(t.ury - 1, t.cy1 - 1); y >= std::max(t.lly, t.cy0); --y) {
      fill_triangle_row(y, t.ury - y, color);
    }
    return;
  }
  for (std::int64_t y = std::max(t.lly, t.cy0); y < std::min(t.ury, t.cy1); ++y) {
    fill_triangle_row(y, y - t.lly, color);
  }
}

namespace {

/// float -> unsigned char as Magic's x86_64 build converts it (through a
/// 32-bit integer); the kernel's weights are positive, so the values stay
/// within 0..255 in practice.
std::uint8_t to_byte(float value) noexcept {
  return static_cast<std::uint8_t>(static_cast<std::int32_t>(value));
}

struct Render {
  const Raster& raster;
  const Plan& plan;
  const Kernel& kernel;
  std::span<const float, kKernelSize + 1> lk;
  std::vector<float> temp;  // Magic's `strip`: 3 floats per kernel column
  std::vector<std::uint8_t> line;

  [[nodiscard]] float weight(std::size_t index) const noexcept {
    return lk[static_cast<std::size_t>(kernel.step[index])];
  }

  /// One column of the kernel window at raster column x + dx: the weighted
  /// sum over dy, stored in temp.
  void column(std::int64_t x, std::int64_t y, int dx) {
    const int d = plan.ds_over_2;
    float r = 0.0F;
    float g = 0.0F;
    float b = 0.0F;
    for (int dy = -d; dy < d; ++dy) {
      if (dy + y >= raster.ysize()) {
        continue;
      }
      const Rgb c = raster.at((x + dx) + (y + dy) * raster.xsize());
      const float w = weight(static_cast<std::size_t>(dy + d));
      r += static_cast<float>(c.r) * w;
      g += static_cast<float>(c.g) * w;
      b += static_cast<float>(c.b) * w;
    }
    const auto at = static_cast<std::size_t>(3 * (dx + d));
    temp[at] = r;
    temp[at + 1] = g;
    temp[at + 2] = b;
  }

  /// One antialiased output pixel sampled at raster (x, y).
  void smooth_pixel(std::int64_t x, std::int64_t y, std::uint8_t* out) {
    const int d = plan.ds_over_2;
    for (int dx = -d; dx < d; ++dx) {
      column(x, y, dx);
    }
    float r = 0.0F;
    float g = 0.0F;
    float b = 0.0F;
    for (std::size_t dx = 0; dx < static_cast<std::size_t>(2 * d); ++dx) {
      const float w = weight(dx);
      r += temp[3 * dx] * w;
      g += temp[3 * dx + 1] * w;
      b += temp[3 * dx + 2] * w;
    }
    r /= kernel.normal;
    g /= kernel.normal;
    b /= kernel.normal;
    out[0] = to_byte(r);
    out[1] = to_byte(g);
    out[2] = to_byte(b);
  }

  /// Output row j of the strip (j = 0 at its top).
  void row(std::int64_t j) {
    const float scale = plan.s.scale;
    const int k = plan.downsample;
    const bool smooth = plan.ds_over_2 != 0;
    const float base = smooth ? static_cast<float>(plan.s.over_2) : 0.0F;
    const std::int64_t y = static_cast<std::int64_t>(base + scale * static_cast<float>(plan.y_pixels - 1 - j)) >> k;
    std::uint8_t* out = line.data();
    for (std::int64_t i = 0; i < plan.im_x; ++i, out += 3) {
      const std::int64_t x = static_cast<std::int64_t>(base + scale * static_cast<float>(i)) >> k;
      if (smooth) {
        smooth_pixel(x, y, out);
        continue;
      }
      const Rgb c = raster.at(x + y * raster.xsize());
      out[0] = c.r;
      out[1] = c.g;
      out[2] = c.b;
    }
  }
};

}  // namespace

bool render_strip(const Raster& raster, const Plan& plan, const Kernel& kernel, std::int64_t im_yoffset,
                  const std::atomic<bool>* cancel, std::ostream& out) {
  Render render{raster, plan, kernel, lanczos_table(), {}, {}};
  render.temp.assign(static_cast<std::size_t>(6 * plan.ds_over_2), 0.0F);
  render.line.assign(static_cast<std::size_t>(3 * plan.im_x), 0);
  const std::int64_t rows = std::min(plan.y_pixels, im_yoffset + 1);
  for (std::int64_t j = 0; j < rows; ++j) {
    if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) {
      return false;
    }
    render.row(j);
    out.write(reinterpret_cast<const char*>(render.line.data()),  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
              static_cast<std::streamsize>(render.line.size()));
  }
  return true;
}

}  // namespace hefesto::plot::pnm_detail
