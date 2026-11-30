// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Start and destination registration and the initial paths (capability
// router-maze "Start and destination registration", "Initial paths").
//
// Q-LEGACY-38 (fix): Magic leaves undo disabled when a start point is on
// the other side of a fence; the engine never touches undo and returns the
// message. Q-LEGACY-112 (proposed): with endpoint expansion off Magic's
// marking adds no start term at all (its own TO-DO note), so the route
// fails; magic-compat OFF adds the tiles under the start point. Q-LEGACY-113
// (proposed, both modes): Magic leaves the connected-tile marks in the
// layout's tiles after a route, so a later route skips tiles it marked;
// the marks here live in the call.
// (Magic ref: mzrouter/mzMain.c:571-710 MZAddStart, MZAddDest,
// mzrouter/mzSubrs.c:290-530 mzMarkConnectedTiles, mzrouter/mzStart.c)
//
// Owner: MZ.

#include "hefesto/db/cell.hpp"
#include "hefesto/tech/technology.hpp"
#include "route/maze/branch_points.hpp"
#include "route/maze/engine.hpp"
#include "route/maze/layout.hpp"

namespace hefesto::route::maze::detail {

namespace {

db::PaintRow fill_row(tech::TileType type) {
  db::PaintRow row{};
  row.fill(type);
  return row;
}

// mzStartTypesMask.
tech::TypeMask start_types() {
  tech::TypeMask m;
  for (tech::TileType t = kSameNode; t <= kDestArea; ++t) {
    if (t != kSameNodeBlock) {
      m.set(t);
    }
  }
  return m;
}

// mzExtendInitPath's orientation after the pseudo path `prev` (Magic
// compares only x, so a contact from the same point is always 'X').
char initial_orient(const Path& prev, std::size_t layer, db::Point p) {
  if (prev.layer != layer) {
    return prev.point.x == p.x ? 'X' : 'O';
  }
  return prev.point.x == p.x ? 'V' : 'H';
}

}  // namespace

// DBPaint of every active route layer connecting to `type` into the
// destination-area cell.
void Engine::paint_dest_layers(const db::Rect& r, tech::TileType type) {
  for (std::size_t li = 0; li < layers_.size(); ++li) {
    const tech::TileType lt = layer_type(li).type;
    if (layer_active(li) && connects(type, lt)) {
      dest_planes_[li].paint(r, fill_row(lt));
    }
  }
}

// mzConnectedTileFunc for one found tile.
void Engine::mark_tile(const db::Rect& r, tech::TileType type, Expand mode, std::vector<Term>& stack) {
  if (mode == Expand::start) {
    start_terms_.insert(start_terms_.begin(), Term{r, type});
  } else if (mode == Expand::dest) {
    paint_dest_layers(r, type);
  }
  stack.push_back(Term{r, type});
}

// mzConnectedSubcellFunc over the given rectangle (both for starts and
// destinations, as in Magic).
void Engine::mark_dest_subcells(const db::Rect& rect) {
  const db::Rect area = clip(clip(rect, cell_bbox_), bounds_);
  search_unexpanded_uses(req_.layout, area,
                         [&](const db::CellUse& use, const db::Rect&) { dest_uses_.insert(&use); });
}

// mzMarkConnectedTiles. Found tiles go just after the current entry of the
// expand list, so the last tile found is expanded next (a stack).
void Engine::mark_connected(const db::Rect& rect, tech::TileType type, Expand mode) {
  std::vector<Term> stack{Term{rect, type}};
  while (!stack.empty()) {
    const Term e = stack.back();
    stack.pop_back();
    if (!db::overlap(bounds_, e.rect)) {
      continue;
    }
    search_tiles(req_.layout, db::expand(e.rect, 1), tech_->connects_to(e.type), false, [&](const LayoutTile& t) {
      Expand& mark = tile_marks_[TileKey{t.def, t.plane, t.local.x0, t.local.y0}];
      if (mark != mode) {
        mark = mode;
        mark_tile(t.root, t.type, mode, stack);
      }
    });
  }
  mark_dest_subcells(rect);
}

// MZAddStart.
void Engine::add_start(db::Point point, tech::TileType type) {
  const bool inside = h_fence_.type_at(point) != kFree;
  if (start_terms_.empty()) {
    inside_fence_ = inside;
    if (inside_fence_) {
      bounds_ = clip(bounds_, db::expand(h_fence_.bounding_box(), 2 * context_radius_));
    }
  } else if (inside != inside_fence_) {
    message("ROUTE-MZ-003", std::string("Start points on both sides of fence.  Arbitrarily choosing those ") +
                                (inside_fence_ ? "inside" : "outside") + " fence.");
    return;
  }
  const db::Rect r{point.x, point.y, point.x, point.y};
  if (req_.style.expand_endpoints) {
    mark_connected(r, type, Expand::start);
    return;
  }
  mark_connected(r, type, Expand::none);
  if (!magic_compat_) {
    // Q-LEGACY-112 OFF: the tiles under the point start the route.
    search_tiles(req_.layout, db::expand(r, 1), tech_->connects_to(type), false, [&](const LayoutTile& t) {
      start_terms_.insert(start_terms_.begin(), Term{t.root, t.type});
    });
  }
}

// MZAddDest.
void Engine::add_dest(const db::Rect& rect, tech::TileType type) {
  if (!req_.style.expand_endpoints) {
    paint_dest_layers(rect, type);
  }
  mark_connected(rect, type, req_.style.expand_endpoints ? Expand::dest : Expand::none);
}

// mzFindSamenodeFunc over a start term's search rectangle.
bool Engine::find_start_point(std::size_t layer, const db::Rect& srect, db::Point& out) const {
  bool found = false;
  layer_type(layer).h.enumerate(srect, start_types(), [&](const StripTile& t) {
    out = db::Point{t.r.x0, t.r.y0};
    found = true;
    return false;
  });
  return found;
}

// The first active layer whose type is `type` (exact) or connects to it;
// layers_.size() when none.
std::size_t Engine::start_layer(tech::TileType type, bool exact) const {
  for (const std::size_t li : active_layers_) {
    const tech::TileType lt = layer_type(li).type;
    if (exact ? lt == type : connects(type, lt)) {
      return li;
    }
  }
  return layers_.size();
}

// mzStart on a contact term: starts on the first active contact joining
// both of the term's layers that has a start point on its first layer.
// Returns the contact's second layer, or layers_.size() when none fits.
std::size_t Engine::start_contact_term(const Term& term, const db::Rect& srect, bool& ok) {
  for (const EngineContact& c : contacts_) {
    if (!types_[c.rt].active || !connects(term.type, layer_type(c.layer1).type) ||
        !connects(term.type, layer_type(c.layer2).type)) {
      continue;
    }
    db::Point p;
    if (find_start_point(c.layer1, srect, p)) {
      ok = init_path(kNoPath, c.layer1, p, 0);
      return c.layer2;
    }
  }
  return layers_.size();
}

// mzStart. Returns false when the start is already on the destination.
bool Engine::start_term(const Term& term) {
  const db::Rect srect{term.rect.x0 - 1, term.rect.y0 - 1, term.rect.x1, term.rect.y1};
  bool ok = true;
  std::size_t layer = start_layer(term.type, true);
  if (layer == layers_.size() && tech_->is_contact(term.type)) {
    layer = start_contact_term(term, srect, ok);
  }
  if (layer == layers_.size()) {
    layer = start_layer(term.type, false);
  }
  if (layer == layers_.size()) {
    return ok;
  }
  db::Point p;
  if (find_start_point(layer, srect, p)) {
    ok = init_path(kNoPath, layer, p, 0);
  }
  return ok;
}

std::uint32_t Engine::walk_code(tech::TileType label) noexcept {
  switch (label) {
    case kFree:
    case kSameNode:
      return kEcAllDirections;
    case kLeftWalk:
      return kEcWalkRight;
    case kRightWalk:
      return kEcWalkLeft;
    case kTopWalk:
      return kEcWalkDown;
    case kBottomWalk:
      return kEcWalkUp;
    case kAboveLrWalk:
    case kBelowLrWalk:
      return kEcWalkLrContact;
    case kAboveUdWalk:
    case kBelowUdWalk:
      return kEcWalkUdContact;
    case kDestArea:
      return kEcComplete;
    default:
      return 0;
  }
}

// mzExtendInitPath. Returns false on a zero-length route.
bool Engine::init_path(PathId prev, std::size_t layer, db::Point p, Cost cost) {
  const tech::TileType label = layer_type(layer).h.type_at(p);
  if (label == kBlocked) {
    return true;
  }
  bool ok = true;
  if (prev == kNoPath) {
    ok = initial_contacts(layer, p);
  }
  std::uint32_t extend = walk_code(label);
  if (label == kFree || label == kSameNode) {
    extend |= kEcUdContacts | kEcLrContacts;
  } else if (label == kDestArea) {
    message("ROUTE-MZ-004", "Zero length route!");
    ok = false;
  }
  if (extend == 0) {
    return false;
  }
  const char orient = prev == kNoPath ? 'O' : initial_orient(paths_[prev], layer, p);
  add_point(prev, p, layer, orient, extend, cost);
  return ok;
}

bool Engine::initial_lr_contact_fits(const StripTile& tile, db::Point p, const EngineType& c) const {
  return maze::initial_lr_contact_fits(magic_compat_, tile.r.x1 - p.x, c.length - c.width);
}

// mzAddInitialContacts.
bool Engine::initial_contacts(std::size_t layer, db::Point p) {
  bool ok = true;
  const std::vector<std::size_t> contacts = layers_[layer].contacts;
  for (const std::size_t ci : contacts) {
    const EngineType& ct = contact_type(ci);
    const std::size_t other = other_layer(ci, layer);
    if (!ct.active || !layer_active(other)) {
      continue;
    }
    const Cost cost = contacts_[ci].cost;
    const StripTile h = ct.h.at(p);
    if (h.type == kSameNode && initial_lr_contact_fits(h, p, ct)) {
      const PathId pseudo = add_raw_path(Path{p, static_cast<std::uint32_t>(layer), 'O', 0, 0, 0, kNoPath});
      ok = init_path(pseudo, other, p, cost);
    }
    const StripTile v = contact_type(ci).v.at(p);
    if (v.type != kSameNode || v.r.y1 - p.y <= ct.length - ct.width) {
      continue;
    }
    const PathId pseudo = add_raw_path(Path{p, static_cast<std::uint32_t>(layer), 'X', 0, 0, 0, kNoPath});
    ok = init_path(pseudo, other, p, cost);
  }
  return ok;
}

PathId Engine::add_raw_path(const Path& p) {
  paths_.push_back(p);
  return static_cast<PathId>(paths_.size() - 1);
}

}  // namespace hefesto::route::maze::detail
