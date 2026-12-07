// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The touched-region highlight (mcp_highlight.hpp). Owner: SHELL.

#include "hefesto/shell/mcp_highlight.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace hefesto::shell::mcp {

namespace {

using hefesto::mcp::Json;

std::optional<db::Coord> to_units(const Json& v, double units_per_micron) {
  const auto d = hefesto::mcp::number_as_double(v);
  if (!d) return std::nullopt;
  const double u = std::round(*d * units_per_micron);
  if (std::fabs(u) > static_cast<double>(db::kInfinity)) return std::nullopt;
  return static_cast<db::Coord>(u);
}

std::optional<db::Rect> to_rect(const Json& r, double units_per_micron) {
  if (!r.is_array() || r.size() != 4) return std::nullopt;
  const auto x0 = to_units(r[0], units_per_micron);
  const auto y0 = to_units(r[1], units_per_micron);
  const auto x1 = to_units(r[2], units_per_micron);
  const auto y1 = to_units(r[3], units_per_micron);
  if (!x0 || !y0 || !x1 || !y1) return std::nullopt;
  return db::Rect{std::min(*x0, *x1), std::min(*y0, *y1), std::max(*x0, *x1), std::max(*y0, *y1)};
}

db::Rect bounding(const std::vector<db::Rect>& rects) {
  db::Rect b = rects.front();
  for (const db::Rect& r : rects) {
    b = db::Rect{std::min(b.x0, r.x0), std::min(b.y0, r.y0), std::max(b.x1, r.x1), std::max(b.y1, r.y1)};
  }
  return b;
}

void add_rect(const Json& r, double units_per_micron, std::vector<db::Rect>& out) {
  if (const auto rect = to_rect(r, units_per_micron)) out.push_back(*rect);
}

}  // namespace

std::vector<db::Rect> touched_regions(const Json& arguments, double units_per_micron) {
  std::vector<db::Rect> out;
  if (!arguments.is_object()) return out;
  if (const auto it = arguments.find("rects"); it != arguments.end() && it->is_array()) {
    for (const Json& r : *it) add_rect(r, units_per_micron, out);
  }
  for (const char* key : {"rect", "region"}) {
    if (const auto it = arguments.find(key); it != arguments.end()) add_rect(*it, units_per_micron, out);
  }
  if (out.size() > kMaxHighlightRegions) out = {bounding(out)};
  return out;
}

void McpHighlight::prune(time_point now) {
  std::erase_if(regions_, [now](const Region& r) { return r.until <= now; });
}

void McpHighlight::add(const std::vector<db::Rect>& regions, time_point now) {
  const std::lock_guard lock{mutex_};
  prune(now);
  for (const db::Rect& r : regions) regions_.push_back(Region{r, now + kHighlightDuration});
  if (regions_.size() > kMaxHighlightRegions) {
    regions_.erase(regions_.begin(), regions_.end() - static_cast<std::ptrdiff_t>(kMaxHighlightRegions));
  }
}

std::vector<PixelRect> McpHighlight::pixels(const render::Camera& camera, double pixel_ratio, time_point now) {
  const std::lock_guard lock{mutex_};
  prune(now);
  std::vector<PixelRect> out;
  out.reserve(regions_.size());
  for (const Region& r : regions_) out.push_back(world_to_pixels(camera, r.rect, pixel_ratio));
  return out;
}

bool McpHighlight::active(time_point now) {
  const std::lock_guard lock{mutex_};
  prune(now);
  return !regions_.empty();
}

}  // namespace hefesto::shell::mcp
