// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Blockage planes and their lazy generation (capability router-maze
// "Blockage model", "Lazy blockage generation").
// (Magic ref: mzrouter/mzBlock.c:117-799 mzBuildMaskDataBlocks,
// mzPaintBlockType, mzBuildFenceBlocks, mzExtendBlockBoundsR,
// mzExtendBlockFunc)
//
// Owner: MZ.

#include "hefesto/db/cell.hpp"
#include "hefesto/tech/technology.hpp"
#include "route/maze/branch_points.hpp"
#include "route/maze/engine.hpp"
#include "route/maze/layout.hpp"

namespace hefesto::route::maze::detail {

namespace {

// DBAllButSpaceAndDRCBits.
tech::TypeMask all_but_space_and_drc() {
  tech::TypeMask m = tech::TypeMask::all();
  for (tech::TileType t = 0; t < tech::kMagnet; ++t) {
    m.clear_type(t);
  }
  return m;
}

}  // namespace

// The contact branch of mzPaintBlockType's same-node test: the first
// contact (contact order) of type t whose residue layer is `u` decides.
bool Engine::contact_same_node_exempt(const EngineType& t, std::size_t u, db::Point ll) const {
  for (const EngineContact& c : contacts_) {
    if (types_[c.rt].type != t.type) {
      continue;
    }
    std::size_t layer = 0;
    if (u == layer_type(c.layer1).type) {
      layer = c.layer1;
    } else if (u == layer_type(c.layer2).type) {
      layer = c.layer2;
    } else {
      continue;
    }
    const bool layer_same = layer_type(layer).h.type_at(ll) == kSameNode;
    if (maze::contact_same_node_exempt(magic_compat_, true, layer_same)) {
      return true;
    }
  }
  return false;
}

// mzPaintBlockType's test for painting blocked material over a start or
// destination node: never on a layer, and on a contact per the residue.
bool Engine::same_node_exempt(const EngineType& t, std::size_t u, db::Point ll) const {
  if (t.h.type_at(ll) != kSameNode) {
    return false;
  }
  return !t.contact || contact_same_node_exempt(t, u, ll);
}

// The two overlapping same-node rectangles (corners prohibited); the
// first is painted with the caller's label.
void Engine::paint_same_node_shape(EngineType& t, const db::Rect& r, std::size_t u, const db::Rect& build_area,
                                   tech::TileType label) {
  const int wl = t.bloat_bot[u] - t.bloat_top[u] + 1;
  const db::PaintRow row = max_row(label);
  const db::Rect first = clip(db::Rect{r.x0 - wl, r.y0, r.x1, r.y1 - wl}, build_area);
  t.h.paint(first, row);
  t.v.paint(first, row);
  const db::Rect second = clip(db::Rect{r.x0, r.y0 - wl, r.x1 - wl, r.y1}, build_area);
  t.h.paint(second, row);
  t.v.paint(second, row);
}

// The label mzPaintBlockType paints for route type `t` around a tile of
// type `u` at `ll`; nullopt when the tile is exempt for `t`.
std::optional<tech::TileType> Engine::block_label(const EngineType& t, std::size_t u, db::Point ll,
                                                  tech::TileType label) const {
  if (label != kSameNode) {
    return same_node_exempt(t, u, ll) ? std::nullopt : std::optional<tech::TileType>{label};
  }
  const bool own_contact = u != kSubcell && tech_->is_contact(static_cast<tech::TileType>(u)) && t.type == u;
  return own_contact ? kBlocked : kSameNode;  // Q-LEGACY-88: a contact never shares its own route type's node
}

// mzPaintBlockType. `u` is a tile type or kSubcell.
void Engine::paint_block(const db::Rect& r, std::size_t u, const db::Rect& build_area, tech::TileType label) {
  const bool subcell = u == kSubcell;
  const tech::PlaneMask u_planes = subcell ? (maze::subcell_blocks_route_types(magic_compat_) ? ~tech::PlaneMask{0} : 0)
                                           : tech_->type_planes(static_cast<tech::TileType>(u));
  for (const std::size_t ti : active_types_) {
    EngineType& t = types_[ti];
    if ((u_planes & t.planes) == 0 || t.bloat_bot[u] < 0) {
      continue;
    }
    const std::optional<tech::TileType> loc = block_label(t, u, {r.x0, r.y0}, label);
    if (!loc) {
      continue;
    }
    if (*loc == kSameNode) {
      paint_same_node_shape(t, r, u, build_area, label);
      continue;
    }
    const int bot = t.bloat_bot[u];
    const int top = t.bloat_top[u];
    const db::Rect block = clip(db::Rect{r.x0 - bot, r.y0 - bot, r.x1 + top, r.y1 + top}, build_area);
    const db::PaintRow row = max_row(*loc);
    t.h.paint(block, row);
    t.v.paint(block, row);
  }
}

// mzBuildMaskDataBlocks.
void Engine::build_mask_data_blocks(const db::Rect& build_area) {
  const db::Rect search = db::expand(build_area, context_radius_);
  tech::TypeMask dest_types = tech::TypeMask::all();
  dest_types.clear_type(kFree);
  for (const std::size_t li : dest_plane_order_) {
    std::vector<StripTile> tiles;
    dest_planes_[li].enumerate(search, dest_types, [&](const StripTile& t) {
      tiles.push_back(t);
      return true;
    });
    for (const StripTile& t : tiles) {
      paint_block(t.r, t.type, build_area, kSameNode);
    }
  }
  search_tiles(req_.layout, search, all_but_space_and_drc(), false, [&](const LayoutTile& t) {
    paint_block(clip(t.root, search), t.type, build_area, kBlocked);
  });
  search_unexpanded_uses(req_.layout, search, [&](const db::CellUse& use, const db::Rect& bbox) {
    paint_block(bbox, kSubcell, build_area, dest_uses_.contains(&use) ? kSameNode : kBlocked);
  });
}

// mzBuildFenceBlocks: inside a fence, every fence-free tile blocks;
// outside, every fence tile, for every active type whatever its plane.
void Engine::build_fence_blocks(const db::Rect& build_area) {
  const db::Rect search = db::expand(build_area, context_radius_);
  tech::TypeMask mask;
  if (inside_fence_) {
    mask.set(kFree);
  } else {
    mask = tech::TypeMask::all();
    mask.clear_type(kFree);
  }
  std::vector<db::Rect> tiles;
  h_fence_.enumerate(search, mask, [&](const StripTile& t) {
    tiles.push_back(t.r);
    return true;
  });
  const db::PaintRow row = max_row(kBlocked);
  for (const db::Rect& r : tiles) {
    for (const std::size_t ti : active_types_) {
      EngineType& t = types_[ti];
      const int d = t.eff_width - 1;
      const db::Rect adjusted = clip(db::Rect{r.x0 - d, r.y0 - d, r.x1, r.y1}, build_area);
      t.h.paint(adjusted, row);
      t.v.paint(adjusted, row);
    }
  }
}

// mzExtendBlockFunc (no bounds hint: the iroute styles have none).
void Engine::generate_piece(const db::Rect& piece) {
  const db::Rect area = db::expand(piece, 2);
  build_mask_data_blocks(area);
  build_fence_blocks(area);
  block_gen_area_ += static_cast<double>(area.width()) * static_cast<double>(area.height());
}

// mzExtendBlockBoundsR.
void Engine::extend_bounds(const db::Rect& r) {
  ++block_gen_calls_;
  const db::Coord inc = 2 * bounds_increment_;
  const db::Rect area{r.x0 - inc, r.y0 - inc, r.x1 + inc, r.y1 + inc};
  h_bounds_.paint(area, bounds_row(kGenBlock));
  tech::TypeMask gen;
  gen.set(kGenBlock);
  std::vector<db::Rect> pieces;
  h_bounds_.enumerate(area, gen, [&](const StripTile& t) {
    pieces.push_back(t.r);
    return true;
  });
  for (const db::Rect& piece : pieces) {
    generate_piece(piece);
  }
  h_bounds_.paint(area, bounds_row(kInBounds));
  v_bounds_.paint(area, bounds_row(kInBounds));
  account_planes();
  check_memory();       // callers stop on interrupted() (Q-LEGACY-48)
  check_generations();  // and on the generation limit (Q-LEGACY-153)
}

// The planes' share of the search-memory account (Q-LEGACY-48). The planes
// keep their tile counts as they are painted, so this is constant time per
// lazy blockage generation (it recounted every tile before, a quarter of
// the samples of LEG-MZ-25's long search).
void Engine::account_planes() {
  std::size_t tiles = h_bounds_.tile_count() + v_bounds_.tile_count();
  for (const EngineType& t : types_) {
    tiles += t.h.tile_count() + t.v.tile_count();
  }
  plane_bytes_ = tiles * kPlaneTileBytes;
}

}  // namespace hefesto::route::maze::detail
