// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Engine setup: the style copy, the derived search quantities and the
// hint, fence and rotate planes (capability router-maze "Derived search
// quantities", "Hint, fence and rotate layers").
// (Magic ref: mzrouter/mzSubrs.c:69-266 mzComputeDerivedParms,
// mzrouter/mzMain.c:460-551 MZInitRoute, mzrouter/mzHint.c:70-196)
//
// Owner: MZ.

#include <algorithm>
#include <limits>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tech/technology.hpp"
#include "route/maze/engine.hpp"
#include "route/maze/layout.hpp"

namespace hefesto::route::maze::detail {

std::size_t PointKeyHash::operator()(const PointKey& k) const noexcept {
  std::uint64_t h = static_cast<std::uint32_t>(k.p.x);
  h = h * 0x9e3779b97f4a7c15ULL + static_cast<std::uint32_t>(k.p.y);
  h = h * 0x9e3779b97f4a7c15ULL + (static_cast<std::uint64_t>(k.layer) << 8U) + static_cast<unsigned char>(k.orient);
  return static_cast<std::size_t>(h ^ (h >> 29U));
}

void NumberLine::insert(db::Coord x) {
  const auto it = std::lower_bound(entries_.begin(), entries_.end(), x);
  if (it == entries_.end() || *it != x) {
    entries_.insert(it, x);
  }
}

std::size_t NumberLine::containing(db::Coord x) const {
  const auto it = std::upper_bound(entries_.begin(), entries_.end(), x);
  return it == entries_.begin() ? 0 : static_cast<std::size_t>(it - entries_.begin()) - 1;
}

Engine::Engine(const RouteRequest& request)
    : req_(request), tech_(request.layout.technology), magic_compat_(request.controls.magic_compat) {}

void Engine::message(std::string_view code, std::string text) {
  result_.messages.push_back(diag::make(code, std::move(text)));
}

int Engine::spacing_of(const EngineType& t, std::size_t u) const noexcept {
  return u < t.spacing.size() ? t.spacing[u] : 0;
}

// The style copy in Magic's list orders.
void Engine::load_style() {
  const MazeStyle& style = req_.style;
  std::vector<std::size_t> layer_rt(style.layers.size());
  std::vector<std::size_t> contact_rt(style.contacts.size());
  types_.resize(style.types.size());
  for (std::size_t i = 0; i < style.types.size(); ++i) {
    const RouteTypeRef ref = style.types[i];
    const RouteType& src = style.route_type(ref);
    EngineType& t = types_[i];
    t.type = src.type;
    t.active = src.active;
    t.contact = ref.kind == RouteTypeRef::Kind::contact;
    t.index = ref.index;
    t.width = src.width;
    t.length = src.length;
    t.spacing.assign(kSubcell + 1, 0);
    std::copy_n(src.spacing.begin(), std::min(src.spacing.size(), kSubcell), t.spacing.begin());
    t.spacing[kSubcell] = src.subcell_spacing;
    t.planes = tech_->type_planes(src.type);
    (t.contact ? contact_rt : layer_rt)[ref.index] = i;
  }
  layers_.resize(style.layers.size());
  for (std::size_t li = 0; li < style.layers.size(); ++li) {
    const RouteLayer& src = style.layers[li];
    EngineLayer& l = layers_[li];
    l = EngineLayer{layer_rt[li], src.h_cost, src.v_cost, src.jog_cost, src.hint_cost, src.over_cost,
                    tech_->home_plane(src.route.type).value_or(0), {}};
  }
  contacts_.resize(style.contacts.size());
  for (std::size_t ci = 0; ci < style.contacts.size(); ++ci) {
    const RouteContact& src = style.contacts[ci];
    contacts_[ci] = EngineContact{contact_rt[ci], src.layer1, src.layer2, src.cost};
  }
  for (std::size_t ci = contacts_.size(); ci-- > 0;) {
    layers_[contacts_[ci].layer1].contacts.push_back(ci);
    if (contacts_[ci].layer2 != contacts_[ci].layer1) {
      layers_[contacts_[ci].layer2].contacts.push_back(ci);
    }
  }
  for (std::size_t li = layers_.size(); li-- > 0;) {
    if (layer_active(li)) {
      active_layers_.push_back(li);
    }
  }
  for (std::size_t ti = types_.size(); ti-- > 0;) {
    if (types_[ti].active) {
      active_types_.push_back(ti);
    }
  }
}

namespace {

std::pair<int, int> bloat_pair(int width, int spacing) {
  return spacing >= 0 ? std::make_pair(width + spacing - 1, spacing) : std::make_pair(-1, -1);
}

}  // namespace

// effWidth, bloatBot and bloatTop of every route type.
void Engine::compute_bloats() {
  for (EngineType& t : types_) {
    t.bloat_bot.assign(kSubcell + 1, -1);
    t.bloat_top.assign(kSubcell + 1, -1);
    if (!t.contact) {
      t.eff_width = t.width;
      for (std::size_t u = 0; u <= kSubcell; ++u) {
        std::tie(t.bloat_bot[u], t.bloat_top[u]) = bloat_pair(t.width, t.spacing[u]);
      }
      continue;
    }
    const EngineContact& c = contacts_[t.index];
    const EngineType& t1 = layer_type(c.layer1);
    const EngineType& t2 = layer_type(c.layer2);
    t.eff_width = std::max({t1.width, t2.width, t.width});
    for (std::size_t u = 0; u <= kSubcell; ++u) {
      const auto own = bloat_pair(t.width, t.spacing[u]);
      const auto one = bloat_pair(t1.width, t1.spacing[u]);
      const auto two = bloat_pair(t2.width, t2.spacing[u]);
      t.bloat_bot[u] = std::max({own.first, one.first, two.first});
      t.bloat_top[u] = std::max({own.second, one.second, two.second});
    }
  }
}

// mzBoundingRect without a bounds hint (MazeStyle carries none): the whole
// plane shrunk by the safe halo.
void Engine::compute_bounds_rect() {
  int max_width = 0;
  int max_spacing = 0;
  for (const EngineType& t : types_) {
    max_width = std::max(max_width, t.width);
    max_spacing = std::max(max_spacing, *std::max_element(t.spacing.begin(), t.spacing.end()));
  }
  const db::Coord halo = 3 * (max_spacing + max_width + 2);
  bounds_ = db::Rect{db::kPlaneMin + halo, db::kPlaneMin + halo, db::kPlaneMax - halo, db::kPlaneMax - halo};
}

void Engine::compute_derived() {
  compute_bloats();
  context_radius_ = 0;
  for (const std::size_t ti : active_types_) {
    const EngineType& t = types_[ti];
    context_radius_ = std::max(context_radius_, *std::max_element(t.bloat_bot.begin(), t.bloat_bot.end()));
  }
  max_walk_ = req_.style.max_walk_length == -1 ? 2 * context_radius_ : req_.style.max_walk_length;
  bounds_increment_ = req_.style.bounds_increment;
  if (bounds_increment_ == -1) {
    int min_pitch = std::numeric_limits<int>::max();
    for (const std::size_t li : active_layers_) {
      const EngineType& t = layer_type(li);
      min_pitch = std::min(min_pitch, t.width + t.spacing[t.type]);
    }
    bounds_increment_ = min_pitch == std::numeric_limits<int>::max() ? 100 : 30 * min_pitch;
  }
  compute_bounds_rect();
}

// mzBuildHFR: magnet, fence and rotate paint within mzBoundingRect.
void Engine::build_hint_planes() {
  const db::Rect bbox = cell_bbox_;
  const db::Rect area{std::max(bounds_.x0, bbox.x0), std::max(bounds_.y0, bbox.y0), std::min(bounds_.x1, bbox.x1),
                      std::min(bounds_.y1, bbox.y1)};
  tech::TypeMask hints;
  hints.set(tech::kMagnet);
  hints.set(tech::kFence);
  hints.set(tech::kRotate);
  const db::PaintRow row = max_row(kHint);
  search_tiles(req_.layout, area, hints, req_.style.top_hints_only, [&](const LayoutTile& t) {
    const db::Rect r{std::max(t.root.x0, area.x0), std::max(t.root.y0, area.y0), std::min(t.root.x1, area.x1),
                     std::min(t.root.y1, area.y1)};
    if (t.type == tech::kMagnet) {
      h_hint_.paint(r, row);
      v_hint_.paint(r, row);
    } else if (t.type == tech::kFence) {
      h_fence_.paint(r, row);
    } else {
      h_rotate_.paint(r, row);
      v_rotate_.paint(r, row);
    }
  });
}

// MZInitRoute.
void Engine::init_route() {
  cell_bbox_ = req_.layout.root->bbox();
  load_style();
  compute_derived();
  build_hint_planes();
  dest_planes_.assign(layers_.size(), StripPlane(false));
  for (std::size_t li = 0; li < layers_.size(); ++li) {
    dest_plane_order_.push_back(li);
  }
  std::stable_sort(dest_plane_order_.begin(), dest_plane_order_.end(),
                   [&](std::size_t a, std::size_t b) { return layers_[a].plane < layers_[b].plane; });
  result_.stats.window_width = req_.style.window_width;
}

}  // namespace hefesto::route::maze::detail
