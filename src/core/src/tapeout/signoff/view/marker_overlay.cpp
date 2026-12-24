// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Sign-off panel's marker overlay (see
// hefesto/tapeout/signoff/view/marker_overlay.hpp; design D15).
//
// Owner: SHELL (round 3).

#include "hefesto/tapeout/signoff/view/marker_overlay.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/display/scene.hpp"
#include "hefesto/display/styles.hpp"
#include "hefesto/view/window.hpp"

namespace hefesto::tapeout::signoff {

namespace {

db::Coord to_internal(std::int64_t dbu, double um_per_unit, double dbu_um) {
  const double value = std::floor(static_cast<double>(dbu) * dbu_um / um_per_unit + 0.5);
  const double limit = static_cast<double>(std::numeric_limits<db::Coord>::max() / 4);
  return static_cast<db::Coord>(std::clamp(value, -limit, limit));
}

std::optional<db::Rect> united(const std::optional<db::Rect>& a, const std::optional<db::Rect>& b) {
  if (!a) {
    return b;
  }
  if (!b) {
    return a;
  }
  return db::Rect{std::min(a->x0, b->x0), std::min(a->y0, b->y0), std::max(a->x1, b->x1), std::max(a->y1, b->y1)};
}

std::optional<db::Rect> bbox(const std::vector<db::Rect>& areas) {
  std::optional<db::Rect> box;
  for (const db::Rect& r : areas) {
    box = united(box, r);
  }
  return box;
}

}  // namespace

struct MarkerOverlay::State {
  std::string top;
  std::vector<db::Rect> areas;
  std::optional<std::size_t> selected;
};

std::optional<db::Rect> marker_rect(const Marker& marker, double um_per_unit, double dbu_um) {
  if (marker.geometry.points.empty() || !(um_per_unit > 0.0) || !(dbu_um > 0.0)) {
    return std::nullopt;
  }
  db::Rect r{std::numeric_limits<db::Coord>::max(), std::numeric_limits<db::Coord>::max(),
             std::numeric_limits<db::Coord>::min(), std::numeric_limits<db::Coord>::min()};
  for (const Point& p : marker.geometry.points) {
    const db::Coord x = to_internal(p.x, um_per_unit, dbu_um);
    const db::Coord y = to_internal(p.y, um_per_unit, dbu_um);
    r = db::Rect{std::min(r.x0, x), std::min(r.y0, y), std::max(r.x1, x), std::max(r.y1, y)};
  }
  r.x1 = std::max(r.x1, r.x0 + 1);  // a point or a line still shows
  r.y1 = std::max(r.y1, r.y0 + 1);
  return r;
}

std::string zoom_command(const db::Rect& area) {
  const std::int64_t grow = std::max<std::int64_t>(std::max(area.width(), area.height()) / 4, 1);
  const auto word = [](std::int64_t v) { return std::to_string(v) + "i"; };
  return "box values " + word(area.x0 - grow) + " " + word(area.y0 - grow) + " " + word(area.x1 + grow) + " " +
         word(area.y1 + grow) + "; findbox zoom";
}

MarkerOverlay::MarkerOverlay() : state_(std::make_shared<State>()) {}

std::optional<db::Rect> MarkerOverlay::show(std::string top, std::span<const Marker> markers, double um_per_unit,
                                            std::optional<std::size_t> selected) {
  const std::optional<db::Rect> before = bbox(state_->areas);
  state_->top = std::move(top);
  state_->areas.clear();
  for (const Marker& m : markers) {
    if (const auto r = marker_rect(m, um_per_unit)) {
      state_->areas.push_back(*r);
    }
  }
  state_->selected = selected && *selected < state_->areas.size() ? selected : std::nullopt;
  return united(before, bbox(state_->areas));
}

std::optional<db::Rect> MarkerOverlay::select(std::optional<std::size_t> index) {
  const std::optional<db::Rect> before = selected_area();
  state_->selected = index && *index < state_->areas.size() ? index : std::nullopt;
  return united(before, selected_area());
}

std::optional<db::Rect> MarkerOverlay::clear() {
  const std::optional<db::Rect> before = bbox(state_->areas);
  state_->areas.clear();
  state_->selected.reset();
  return before;
}

const std::vector<db::Rect>& MarkerOverlay::areas() const noexcept { return state_->areas; }

std::optional<std::size_t> MarkerOverlay::selected() const noexcept { return state_->selected; }

std::optional<db::Rect> MarkerOverlay::selected_area() const {
  if (!state_->selected) {
    return std::nullopt;
  }
  return state_->areas[*state_->selected];
}

const std::string& MarkerOverlay::top() const noexcept { return state_->top; }

view::HighlightClient MarkerOverlay::client() const {
  return [state = state_](const view::HighlightContext& ctx, display::HighlightScene& out) {
    const db::CellDef* root = ctx.window.root();
    if (root == nullptr || state->areas.empty() || root->name() != state->top) {
      return;
    }
    for (std::size_t i = 0; i < state->areas.size(); ++i) {
      const db::Rect& r = state->areas[i];
      if (!db::touch(r, ctx.area)) {
        continue;
      }
      display::HighlightItem item;
      const bool chosen = state->selected == i;
      item.shape = chosen ? display::HighlightShape::box : display::HighlightShape::outline;
      item.style = chosen ? display::kStyleMediumHighlights : display::kStyleOutlineHighlights;
      item.rect = r;
      out.items.push_back(std::move(item));
    }
  };
}

bool MarkerOverlay::install(view::HighlightLayer& layer) const {
  return layer.add_client(std::string{kSignoffMarkerClient}, client());
}

}  // namespace hefesto::tapeout::signoff
