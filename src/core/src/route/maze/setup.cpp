// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Engine setup: the style copy, the derived search quantities and the
// hint, fence and rotate planes (capability router-maze "Derived search
// quantities", "Hint, fence and rotate layers").
// (Magic ref: mzrouter/mzSubrs.c:69-266 mzComputeDerivedParms,
// mzrouter/mzMain.c:460-551 MZInitRoute, mzrouter/mzHint.c:25-150)
//
// Owner: MZ.

#include <algorithm>
#include <cstdint>
#include <limits>
#include <tuple>

#include "hefesto/db/cell.hpp"
#include "hefesto/tech/technology.hpp"
#include "route/maze/engine.hpp"
#include "route/maze/layout.hpp"

namespace hefesto::route::maze::detail {

std::size_t PointKeyHash::operator()(const PointKey& k) const noexcept {
  std::uint64_t h = static_cast<std::uint32_t>(k.p.x);
  h = h * 0x9e3779b97f4a7c15ULL + static_cast<std::uint32_t>(k.p.y);
  h = h * 0x9e3779b97f4a7c15ULL + (static_cast<std::uint64_t>(k.layer) << 8U) + static_cast<unsigned char>(k.orient);
  const std::size_t mixed = h ^ (h >> 29U);  // std::uint64_t is unsigned long or unsigned long long
  return mixed;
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

bool Engine::connects(tech::TileType a, tech::TileType b) const {
  return tech_->connects_to(a).test(b);
}

// The style copy in Magic's list orders (MZCopyParms keeps them).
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
    layers_[li] = EngineLayer{layer_rt[li],     src.h_cost,    src.v_cost,
                              src.jog_cost,     src.hint_cost, src.over_cost,
                              tech_->home_plane(src.route.type).value_or(0), {}};
  }
  contacts_.resize(style.contacts.size());
  for (std::size_t ci = 0; ci < style.contacts.size(); ++ci) {
    const RouteContact& src = style.contacts[ci];
    contacts_[ci] = EngineContact{contact_rt[ci], src.layer1, src.layer2, src.cost};
  }
  link_contacts();
}

// rl_contactL (reverse contact order) and the active lists of
// mzComputeDerivedParms (reverse layer and type order).
void Engine::link_contacts() {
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

// A derived quantity summed in 64 bits, saturated to int: a rescaled width
// or spacing saturates at INT_MAX (iroute's scaled_value), so sums of them
// may not fit an int (both modes).
int saturated(std::int64_t value) {
  return static_cast<int>(
      std::clamp<std::int64_t>(value, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
}

std::pair<int, int> bloat_pair(int width, int spacing) {
  return spacing >= 0 ? std::make_pair(saturated(std::int64_t{width} + spacing - 1), spacing) : std::make_pair(-1, -1);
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

// mzBoundingRect without a bounds hint (the iroute styles carry none): the
// whole plane shrunk by the safe halo.
void Engine::compute_bounds_rect() {
  int max_width = 0;
  int max_spacing = 0;
  for (const EngineType& t : types_) {
    max_width = std::max(max_width, t.width);
    max_spacing = std::max(max_spacing, *std::max_element(t.spacing.begin(), t.spacing.end()));
  }
  // At most INT_MAX, so the shrunk plane below stays representable (it is
  // empty for such widths).
  const db::Coord halo = saturated(3 * (std::int64_t{max_spacing} + max_width + 2));
  bounds_ = db::Rect{db::kPlaneMin + halo, db::kPlaneMin + halo, db::kPlaneMax - halo, db::kPlaneMax - halo};
}

// The automatic bounds increment: 30 times the smallest active layer pitch
// (width + own spacing), 100 without one. Q-LEGACY-146 (both modes): a
// layer of pitch 0 or less (no DRC width or spacing rule, as the derived
// sky130A style's metalrdl) is skipped; Magic takes its pitch 0, so every
// lazy blockage generation covers a point and the search never ends.
int Engine::automatic_bounds_increment() const {
  std::int64_t min_pitch = 0;
  for (const std::size_t li : active_layers_) {
    const EngineType& t = layer_type(li);
    const std::int64_t pitch = std::int64_t{t.width} + t.spacing[t.type];
    if (pitch > 0 && (min_pitch == 0 || pitch < min_pitch)) {
      min_pitch = pitch;
    }
  }
  return min_pitch == 0 ? 100 : saturated(30 * min_pitch);
}

void Engine::compute_derived() {
  compute_bloats();
  context_radius_ = 0;
  for (const std::size_t ti : active_types_) {
    const EngineType& t = types_[ti];
    context_radius_ = std::max(context_radius_, *std::max_element(t.bloat_bot.begin(), t.bloat_bot.end()));
  }
  max_walk_ =
      req_.style.max_walk_length == -1 ? saturated(2 * std::int64_t{context_radius_}) : req_.style.max_walk_length;
  bounds_increment_ = req_.style.bounds_increment;
  if (bounds_increment_ == -1) {
    bounds_increment_ = automatic_bounds_increment();
  }
  // Q-LEGACY-114 (standing rule): a bounds increment below 1 generates no
  // blockage and the extenders' coverage loop never ends in Magic.
  bounds_increment_ = std::max(bounds_increment_, 1);
  compute_bounds_rect();
}

// mzBuildHFR: magnet, fence and rotate paint within mzBoundingRect.
void Engine::build_hint_planes() {
  const db::Rect area = clip(bounds_, cell_bbox_);
  tech::TypeMask hints;
  hints.set(tech::kMagnet);
  hints.set(tech::kFence);
  hints.set(tech::kRotate);
  const db::PaintRow row = max_row(kHint);
  search_tiles(req_.layout, area, hints, req_.style.top_hints_only, [&](const LayoutTile& t) {
    const db::Rect r = clip(t.root, area);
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
  dest_planes_.clear();
  for (std::size_t li = 0; li < layers_.size(); ++li) {
    dest_planes_.emplace_back(false);
  }
  for (std::size_t li = 0; li < layers_.size(); ++li) {
    dest_plane_order_.push_back(li);
  }
  std::stable_sort(dest_plane_order_.begin(), dest_plane_order_.end(),
                   [&](std::size_t a, std::size_t b) { return layers_[a].plane < layers_[b].plane; });
  result_.stats.window_width = req_.style.window_width;
}

}  // namespace hefesto::route::maze::detail
