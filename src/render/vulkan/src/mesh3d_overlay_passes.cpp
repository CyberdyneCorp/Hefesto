// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The CPU side of the heat-map and edge-overlay passes, and
// project_to_window (task 15.1, design D16). See mesh3d_overlay_passes.hpp.
// Owner: RENDER3D.

#include "mesh3d_overlay_passes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <utility>

namespace hefesto::render {

namespace mesh3d {

namespace {

bool finite(std::initializer_list<float> values) {
  return std::ranges::all_of(values, [](float v) { return std::isfinite(v); });
}

std::uint32_t pack_rgb(const std::array<std::uint8_t, 3>& rgb) {
  return std::uint32_t{rgb[0]} | (std::uint32_t{rgb[1]} << 8U) | (std::uint32_t{rgb[2]} << 16U) | (0xFFU << 24U);
}

float rel(float v, double origin) {
  return static_cast<float>(static_cast<double>(v) - origin);
}

}  // namespace

Mat chunk_matrix(const view3d::Matrix4& m, double ox, double oy, double s) {
  Mat c{};
  for (std::size_t i = 0; i < 16; ++i) c[i] = static_cast<double>(m[i]);
  for (std::size_t r = 0; r < 4; ++r) {
    c[r] *= s;
    c[4 + r] *= s;
    c[8 + r] = -c[8 + r];
    c[12 + r] = (c[r] * ox) + (c[4 + r] * oy) + c[12 + r];
  }
  for (std::size_t col = 0; col < 4; ++col) {
    const double y = c[(col * 4) + 1];
    const double z = c[(col * 4) + 2];
    const double w = c[(col * 4) + 3];
    c[(col * 4) + 1] = -y;
    c[(col * 4) + 2] = 0.5 * (w - z);
  }
  return c;
}

double xy_scale_of(const DrawParams& p) {
  return std::isfinite(p.xy_scale) && p.xy_scale > 0.0F ? static_cast<double>(p.xy_scale) : 1.0;
}

Instances<GpuHeat> heat_instances(std::span<const ColoredPrism> prisms, const std::array<double, 2>& origin) {
  Instances<GpuHeat> out;
  out.truncated = prisms.size() > kMaxHeatPrisms;
  const std::span<const ColoredPrism> read = prisms.first(std::min(prisms.size(), kMaxHeatPrisms));
  const auto first = std::ranges::find_if(read, [](const ColoredPrism& p) {
    return finite({p.x0, p.y0, p.x1, p.y1, p.z_bottom, p.z_top});
  });
  if (first == read.end()) {
    return out;
  }
  const auto ox = static_cast<double>(std::min(first->x0, first->x1));
  const auto oy = static_cast<double>(std::min(first->y0, first->y1));
  out.origin = {origin[0] + ox, origin[1] + oy};
  out.gpu.reserve(static_cast<std::size_t>(read.end() - first));
  for (auto it = first; it != read.end(); ++it) {
    const ColoredPrism& p = *it;
    if (!finite({p.x0, p.y0, p.x1, p.y1, p.z_bottom, p.z_top})) {
      continue;
    }
    out.gpu.push_back(GpuHeat{rel(std::min(p.x0, p.x1), ox), rel(std::min(p.y0, p.y1), oy),
                              rel(std::max(p.x0, p.x1), ox), rel(std::max(p.y0, p.y1), oy),
                              std::min(p.z_bottom, p.z_top), std::max(p.z_bottom, p.z_top), pack_rgb(p.rgb)});
  }
  return out;
}

Instances<GpuEdge> edge_instances(std::span<const OverlayEdge> edges, const std::array<double, 2>& origin) {
  Instances<GpuEdge> out;
  out.truncated = edges.size() > kMaxOverlayEdges;
  const std::span<const OverlayEdge> read = edges.first(std::min(edges.size(), kMaxOverlayEdges));
  const auto drawable = [](const OverlayEdge& e) { return finite({e.x0, e.y0, e.z0, e.x1, e.y1, e.z1}); };
  const auto first = std::ranges::find_if(read, drawable);
  if (first == read.end()) {
    return out;
  }
  const auto ox = static_cast<double>(first->x0);
  const auto oy = static_cast<double>(first->y0);
  out.origin = {origin[0] + ox, origin[1] + oy};
  out.gpu.reserve(static_cast<std::size_t>(read.end() - first));
  for (auto it = first; it != read.end(); ++it) {
    const OverlayEdge& e = *it;
    if (drawable(e)) {
      out.gpu.push_back(
          GpuEdge{rel(e.x0, ox), rel(e.y0, oy), e.z0, rel(e.x1, ox), rel(e.y1, oy), e.z1, pack_rgb(e.rgb)});
    }
  }
  return out;
}

float heat_alpha_of(const DrawParams& p) {
  return std::isfinite(p.heat_alpha) ? std::clamp(p.heat_alpha, 0.0F, 1.0F) : 1.0F;
}

float edge_width_of(const DrawParams& p) {
  return std::isfinite(p.edge_width_px) ? std::clamp(p.edge_width_px, kMinEdgeWidthPx, kMaxEdgeWidthPx)
                                        : kDefaultEdgeWidthPx;
}

}  // namespace mesh3d

std::optional<WindowPoint> project_to_window(const view3d::ViewState& view, const DrawParams& params, int width_px,
                                             int height_px, double x, double y, double z) {
  if (width_px <= 0 || height_px <= 0 || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
    return std::nullopt;
  }
  const view3d::Matrix4 m = view3d::matrix(view, width_px, height_px, params.projection);
  const mesh3d::Mat c =
      mesh3d::chunk_matrix(m, params.overlay_origin[0], params.overlay_origin[1], mesh3d::xy_scale_of(params));
  const double mz = -z * static_cast<double>(view.scale_z);  // the model's z, as the shaders place it
  std::array<double, 4> clip{};
  for (std::size_t r = 0; r < 4; ++r) clip[r] = (c[r] * x) + (c[4 + r] * y) + (c[8 + r] * mz) + c[12 + r];
  if (!(clip[3] > 0.0) || !std::isfinite(clip[3])) {
    return std::nullopt;  // behind the eye
  }
  const WindowPoint p{(clip[0] / clip[3] + 1.0) * 0.5 * width_px, (clip[1] / clip[3] + 1.0) * 0.5 * height_px,
                      clip[2] / clip[3]};
  if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.depth)) {
    return std::nullopt;
  }
  return p;
}

}  // namespace hefesto::render
