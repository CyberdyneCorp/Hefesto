// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Destination areas, alignments and walks (capability router-maze
// "Destination areas").
//
// Q-LEGACY-93 (fix): Magic's third and fourth passes call the contact-walk
// functions through DBTreeSrTiles with the wrong argument and have no
// effect; they are not written.
// Q-LEGACY-111 (proposed fix, both modes): Magic's mzCWalksFunc2 takes two
// parameters but DBSrPaintArea passes three, so its data pointer is the
// tile's split information (0) and the first contact walk dereferences a
// null pointer (LEG-MZ-15 ends in SIGSEGV). Hefesto paints the contact
// walks the function was written to paint.
// (Magic ref: mzrouter/mzBlock.c:842-1487)
//
// Owner: MZ.

#include "route/maze/engine.hpp"

namespace hefesto::route::maze::detail {

namespace {

constexpr std::size_t kNone = static_cast<std::size_t>(-1);

}  // namespace

std::size_t Engine::active_type_of(tech::TileType type) const {
  for (const std::size_t ti : active_types_) {
    if (types_[ti].type == type) {
      return ti;
    }
  }
  return kNone;
}

// The tiles of the destination-area cell within mzBoundingRect, planes in
// order (DBTreeSrTiles over mzDestAreasUse).
std::vector<Term> Engine::dest_area_tiles() const {
  db::Rect bbox;
  bool any = false;
  for (const StripPlane& p : dest_planes_) {
    const db::Rect b = p.bounding_box();
    if (!b.is_null()) {
      bbox = any ? db::include(bbox, b) : b;
      any = true;
    }
  }
  std::vector<Term> out;
  if (!any) {
    return out;
  }
  const db::Rect area = clip(bounds_, bbox);
  tech::TypeMask paint = tech::TypeMask::all();
  paint.clear_type(kFree);
  for (const std::size_t li : dest_plane_order_) {
    dest_planes_[li].enumerate(area, paint, [&](const StripTile& t) {
      out.push_back(Term{t.r, t.type});
      return true;
    });
  }
  return out;
}

// mzDestAreaFunc. Returns false to stop the pass (no active route type).
bool Engine::paint_dest_area(const Term& d) {
  extend_bounds(d.rect);
  const std::size_t ti = active_type_of(d.type);
  if (ti == kNone) {
    return false;
  }
  EngineType& t = types_[ti];
  const db::PaintRow row = max_row(kDestArea);
  const db::Rect a{d.rect.x0, d.rect.y0 - t.width, d.rect.x1 - t.width, d.rect.y1};
  t.h.paint(a, row);
  t.v.paint(a, row);
  const db::Rect b{d.rect.x0 - t.width, d.rect.y0, d.rect.x1, d.rect.y1 - t.width};
  t.h.paint(b, row);
  t.v.paint(b, row);
  return true;
}

// mzHWalksFunc: x alignments and left/right walks of one destination tile.
void Engine::h_walks(std::size_t rt, const StripTile& tile, std::vector<Walk>& walks) {
  x_align_.insert(tile.r.x0);
  x_align_.insert(tile.r.x1);
  const StripPlane& h = types_[rt].h;
  for (StripTile n = h.bl(tile); n.r.y0 < tile.r.y1 && n.type != kBoundary; n = h.rt(n)) {
    if (n.type == kSameNode) {
      walks.push_back(Walk{rt,
                           {std::max(n.r.x0, n.r.x1 - max_walk_), std::max(tile.r.y0, n.r.y0), n.r.x1,
                            std::min(tile.r.y1, n.r.y1)},
                           kLeftWalk});
    }
  }
  for (StripTile n = h.tr(tile); n.r.y1 > tile.r.y0 && n.type != kBoundary; n = h.lb(n)) {
    if (n.type == kSameNode) {
      walks.push_back(Walk{rt,
                           {n.r.x0, std::max(tile.r.y0, n.r.y0), std::min(n.r.x1, n.r.x0 + max_walk_),
                            std::min(tile.r.y1, n.r.y1)},
                           kRightWalk});
    }
  }
}

// mzVWalksFunc: y alignments and bottom/top walks of one destination tile.
void Engine::v_walks(std::size_t rt, const StripTile& tile, std::vector<Walk>& walks) {
  y_align_.insert(tile.r.y0);
  y_align_.insert(tile.r.y1);
  const StripPlane& v = types_[rt].v;
  for (StripTile n = v.lb(tile); n.r.x0 < tile.r.x1 && n.type != kBoundary; n = v.tr(n)) {
    if (n.type == kSameNode) {
      walks.push_back(Walk{rt,
                           {std::max(tile.r.x0, n.r.x0), std::max(n.r.y0, n.r.y1 - max_walk_),
                            std::min(tile.r.x1, n.r.x1), n.r.y1},
                           kBottomWalk});
    }
  }
  for (StripTile n = v.rt(tile); n.r.x1 > tile.r.x0 && n.type != kBoundary; n = v.bl(n)) {
    if (n.type == kSameNode) {
      walks.push_back(Walk{rt,
                           {std::max(tile.r.x0, n.r.x0), n.r.y0, std::min(tile.r.x1, n.r.x1),
                            std::min(n.r.y1, n.r.y0 + max_walk_)},
                           kTopWalk});
    }
  }
}

// mzLRCWalksFunc / mzUDCWalksFunc with mzCWalksFunc2 (Q-LEGACY-111): the
// places over destination tile `tile` of route type `rt` where an active
// contact fits become contact walks on the contact's other layer.
void Engine::contact_walks(std::size_t rt, const StripTile& tile, bool lr, std::vector<Walk>& walks) const {
  tech::TypeMask ok;
  ok.set(kFree);
  ok.set(kSameNode);
  for (const EngineContact& c : contacts_) {
    if (!types_[c.rt].active) {
      continue;
    }
    std::size_t other = 0;
    tech::TileType label = kFree;
    if (layers_[c.layer1].rt == rt) {
      other = layers_[c.layer2].rt;
      label = lr ? kAboveLrWalk : kAboveUdWalk;
    } else if (layers_[c.layer2].rt == rt) {
      other = layers_[c.layer1].rt;
      label = lr ? kBelowLrWalk : kBelowUdWalk;
    } else {
      continue;
    }
    const StripPlane& plane = lr ? types_[c.rt].h : types_[c.rt].v;
    plane.enumerate(tile.r, ok, [&](const StripTile& t) {
      walks.push_back(Walk{other, clip(t.r, tile.r), label});
      return true;
    });
  }
}

// mzDestWalksFunc. Returns false to stop the pass (no active route type).
bool Engine::dest_walks(const Term& d, std::vector<Walk>& walks) {
  const std::size_t ti = active_type_of(d.type);
  if (ti == kNone) {
    return false;
  }
  tech::TypeMask dest;
  dest.set(kDestArea);
  const auto collect = [&](const StripPlane& plane) {
    std::vector<StripTile> tiles;
    plane.enumerate(d.rect, dest, [&](const StripTile& t) {
      tiles.push_back(t);
      return true;
    });
    return tiles;
  };
  const std::vector<StripTile> h_tiles = collect(types_[ti].h);
  const std::vector<StripTile> v_tiles = collect(types_[ti].v);
  for (const StripTile& t : h_tiles) {
    h_walks(ti, t, walks);
  }
  for (const StripTile& t : v_tiles) {
    v_walks(ti, t, walks);
  }
  for (const StripTile& t : h_tiles) {
    contact_walks(ti, t, true, walks);
  }
  for (const StripTile& t : v_tiles) {
    contact_walks(ti, t, false, walks);
  }
  return true;
}

// mzBuildDestAreaBlocks: blockage around each destination tile and its
// destination labels, then the alignments and walks, then the walks
// painted (existing walks would interfere with finding new ones).
void Engine::build_dest_area_blocks() {
  const std::vector<Term> tiles = dest_area_tiles();
  for (const Term& d : tiles) {
    if (!paint_dest_area(d)) {
      break;
    }
  }
  std::vector<Walk> walks;
  for (const Term& d : tiles) {
    if (!dest_walks(d, walks)) {
      break;
    }
  }
  for (const Walk& w : walks) {
    const db::PaintRow row = max_row(w.label);
    types_[w.rt].h.paint(w.rect, row);
    types_[w.rt].v.paint(w.rect, row);
  }
}

}  // namespace hefesto::route::maze::detail
