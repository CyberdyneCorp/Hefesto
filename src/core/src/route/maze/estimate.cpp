// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The estimate plane (see estimate.hpp).
//
// Owner: MZ.

#include "route/maze/estimate.hpp"

#include <algorithm>
#include <map>
#include <utility>

#include "route/maze/heap.hpp"

namespace hefesto::route::maze::detail {

namespace {

// mzEstimate.c MIN_FINITE_COORDINATE / MAX_FINITE_COORDINATE.
constexpr db::Coord kMaxFinite = db::kInfinity - 10;
constexpr db::Coord kMinFinite = db::kMinusInfinity + 10;

constexpr std::uint32_t kLeftSentinel = 0;
constexpr std::uint32_t kRightSentinel = 1;
constexpr std::uint32_t kTopSentinel = 2;
constexpr std::uint32_t kBottomSentinel = 3;
constexpr tech::TileType kSentinelType = 0xffff;

bool finite(db::Coord c) noexcept {
  return c >= kMinFinite && c <= kMaxFinite;
}

}  // namespace

// --- Navigation ------------------------------------------------------------

// GOTOPOINT (tiles/tile.h): the vertical move, then the horizontal one.
EstimatePlane::Index EstimatePlane::locate(db::Point p, Index tp) const noexcept {
  if (p.y < bottom(tp)) {
    do {
      tp = tiles_[tp].lb;
    } while (p.y < bottom(tp));
  } else {
    while (p.y >= top(tp)) {
      tp = tiles_[tp].rt;
    }
  }
  return p.x < left(tp) ? locate_left(p, tp) : locate_right(p, tp);
}

// GOTOPOINT's leftward walk.
EstimatePlane::Index EstimatePlane::locate_left(db::Point p, Index tp) const noexcept {
  do {
    do {
      tp = tiles_[tp].bl;
    } while (p.x < left(tp));
    if (p.y < top(tp)) {
      break;
    }
    do {
      tp = tiles_[tp].rt;
    } while (p.y >= top(tp));
  } while (p.x < left(tp));
  return tp;
}

// GOTOPOINT's rightward walk.
EstimatePlane::Index EstimatePlane::locate_right(db::Point p, Index tp) const noexcept {
  while (p.x >= right(tp)) {
    do {
      tp = tiles_[tp].tr;
    } while (p.x >= right(tp));
    if (p.y >= bottom(tp)) {
      break;
    }
    do {
      tp = tiles_[tp].lb;
    } while (p.y < bottom(tp));
  }
  return tp;
}

EstimatePlane::Index EstimatePlane::next_right(Index t, db::Coord y) const noexcept {
  Index r = tiles_[t].tr;
  while (bottom(r) > y) {
    r = tiles_[r].lb;
  }
  return r;
}

EstimatePlane::Index EstimatePlane::next_up(Index t, db::Coord x) const noexcept {
  Index r = tiles_[t].rt;
  while (left(r) > x) {
    r = tiles_[r].bl;
  }
  return r;
}

EstimatePlane::Index EstimatePlane::next_left(Index t, db::Coord y) const noexcept {
  Index r = tiles_[t].bl;
  while (top(r) <= y) {
    r = tiles_[r].rt;
  }
  return r;
}

EstimatePlane::Index EstimatePlane::next_down(Index t, db::Coord x) const noexcept {
  Index r = tiles_[t].lb;
  while (right(r) <= x) {
    r = tiles_[r].tr;
  }
  return r;
}

// TiSplitX (tiles/tile.c): the new right part is space.
EstimatePlane::Index EstimatePlane::split_x(Index t, db::Coord x) {
  const auto n = static_cast<Index>(tiles_.size());
  ETile fresh;
  fresh.x0 = x;
  fresh.y0 = tiles_[t].y0;
  fresh.bl = t;
  fresh.tr = tiles_[t].tr;
  fresh.rt = tiles_[t].rt;
  tiles_.push_back(fresh);
  Index tp = tiles_[t].tr;
  for (; tiles_[tp].bl == t; tp = tiles_[tp].lb) {
    tiles_[tp].bl = n;
  }
  tiles_[t].tr = n;
  for (tp = tiles_[t].rt; left(tp) >= x; tp = tiles_[tp].bl) {
    tiles_[tp].lb = n;
  }
  tiles_[t].rt = tp;
  for (tp = tiles_[t].lb; right(tp) <= x; tp = tiles_[tp].tr) {
  }
  tiles_[n].lb = tp;
  while (tiles_[tp].rt == t) {
    tiles_[tp].rt = n;
    tp = tiles_[tp].tr;
  }
  return n;
}

// TiSplitY (tiles/tile.c): the new upper part is space.
EstimatePlane::Index EstimatePlane::split_y(Index t, db::Coord y) {
  const auto n = static_cast<Index>(tiles_.size());
  ETile fresh;
  fresh.x0 = tiles_[t].x0;
  fresh.y0 = y;
  fresh.lb = t;
  fresh.rt = tiles_[t].rt;
  fresh.tr = tiles_[t].tr;
  tiles_.push_back(fresh);
  Index tp = tiles_[t].rt;
  for (; tiles_[tp].lb == t; tp = tiles_[tp].bl) {
    tiles_[tp].lb = n;
  }
  tiles_[t].rt = n;
  for (tp = tiles_[t].tr; bottom(tp) >= y; tp = tiles_[tp].lb) {
    tiles_[tp].bl = n;
  }
  tiles_[t].tr = tp;
  for (tp = tiles_[t].bl; top(tp) <= y; tp = tiles_[tp].rt) {
  }
  tiles_[n].bl = tp;
  while (tiles_[tp].tr == t) {
    tiles_[tp].tr = n;
    tp = tiles_[tp].rt;
  }
  return n;
}

// --- Loading the canonical plane --------------------------------------------

void EstimatePlane::load(const StripPlane& painted) {
  std::vector<StripTile> found;
  painted.enumerate(db::whole_plane(), tech::TypeMask::all(), [&](const StripTile& t) {
    found.push_back(t);
    return true;
  });
  db::Rect ext = found.front().r;
  for (const StripTile& t : found) {
    ext = db::include(ext, t.r);
  }
  tiles_.clear();
  tiles_.resize(4);
  const db::Rect sentinels[4] = {
      {ext.x0 - 1, ext.y0 - 1, ext.x0, ext.y1 + 1},  // left
      {ext.x1, ext.y0 - 1, ext.x1 + 1, ext.y1 + 1},  // right
      {ext.x0 - 1, ext.y1, ext.x1 + 1, ext.y1 + 1},  // top
      {ext.x0 - 1, ext.y0 - 1, ext.x1 + 1, ext.y0},  // bottom
  };
  for (Index s = 0; s < 4; ++s) {
    ETile& t = tiles_[s];
    t = ETile{sentinels[s].x0, sentinels[s].y0, s, s, s, s, kSentinelType, true, sentinels[s].x1, sentinels[s].y1, 0, 0, {}};
  }
  std::map<std::pair<db::Coord, db::Coord>, Index> by_corner;
  for (const StripTile& t : found) {
    const auto i = static_cast<Index>(tiles_.size());
    by_corner.emplace(std::make_pair(t.r.x0, t.r.y0), i);
    ETile e;
    e.x0 = t.r.x0;
    e.y0 = t.r.y0;
    e.type = t.type;
    tiles_.push_back(e);
    if (t.type != kFree) {
      solids_.push_back(i);
    }
  }
  const auto index_at = [&](db::Point p) {
    const StripTile t = painted.at(p);
    return by_corner.at(std::make_pair(t.r.x0, t.r.y0));
  };
  for (std::size_t k = 0; k < found.size(); ++k) {
    const db::Rect& r = found[k].r;
    ETile& e = tiles_[k + 4];
    e.tr = r.x1 >= ext.x1 ? kRightSentinel : index_at({r.x1, r.y1 - 1});
    e.rt = r.y1 >= ext.y1 ? kTopSentinel : index_at({r.x1 - 1, r.y1});
    e.bl = r.x0 <= ext.x0 ? kLeftSentinel : index_at({r.x0 - 1, r.y0});
    e.lb = r.y0 <= ext.y0 ? kBottomSentinel : index_at({r.x0, r.y0 - 1});
  }
  hint_ = 4;
}

// --- mzSplitTiles ------------------------------------------------------------

void EstimatePlane::split_rays(Index pt, db::Point p) {
  Index t = next_right(pt, p.y);
  while (is_space(t) && bottom(t) != p.y && t != kRightSentinel) {
    t = split_y(t, p.y);
    t = next_right(t, p.y);
  }
  t = next_up(pt, p.x);
  while (is_space(t) && left(t) != p.x && t != kTopSentinel) {
    t = split_x(t, p.x);
    t = next_up(t, p.x);
  }
  t = next_left(pt, p.y);
  while (is_space(t) && bottom(t) != p.y && t != kLeftSentinel) {
    t = split_y(t, p.y);
    t = next_left(t, p.y);
  }
  t = next_down(pt, p.x);
  while (is_space(t) && left(t) != p.x && t != kBottomSentinel) {
    t = split_x(t, p.x);
    t = next_down(t, p.x);
  }
}

void EstimatePlane::split_at(db::Point p) {
  if (!finite(p.x) || !finite(p.y)) {
    return;
  }
  const Index pt = locate(p, hint_);
  split_rays(pt, p);
  if (!is_space(pt)) {
    return;
  }
  if (p.x != left(pt)) {
    const Index other = split_x(pt, p.x);
    if (p.y != bottom(other)) {
      split_y(other, p.y);
    }
  }
  if (p.y != bottom(pt)) {
    split_y(pt, p.y);
  }
}

// --- Costs and the corner Dijkstra --------------------------------------------

void EstimatePlane::assign_costs(int space_h, int space_v) {
  for (ETile& t : tiles_) {
    if (t.sentinel) {
      continue;
    }
    if (t.type == kEstDest) {
      t.h = 0;
      t.v = 0;
    } else if (t.type == kFree) {
      t.h = space_h;
      t.v = space_v;
    } else {
      t.h = kIntMax;
      t.v = kIntMax;
    }
  }
}

// The corner-vertex state of the Dijkstra (mzAssignVertexCosts).
struct VertexTable {
  std::map<std::pair<db::Coord, db::Coord>, std::uint32_t> index;
  std::vector<db::Point> points;
  std::vector<Cost> cost;
  std::vector<bool> done;

  std::uint32_t id(db::Point p) {
    const auto [it, inserted] = index.emplace(std::make_pair(p.x, p.y), static_cast<std::uint32_t>(points.size()));
    if (inserted) {
      points.push_back(p);
      cost.push_back(kCostMax);
      done.push_back(false);
    }
    return it->second;
  }
};

namespace {

// Relaxes the edge from `from` to the vertex at `to` with `rate` per unit.
void relax(VertexTable& vx, MagicHeap& heap, std::uint32_t from, db::Point to, int rate, Cost distance) {
  if (rate == kIntMax) {
    return;
  }
  const Cost next = sat_add(sat_mul(rate, distance), vx.cost[from]);
  const std::uint32_t target = vx.id(to);
  if (next < vx.cost[target]) {
    vx.cost[target] = next;
    heap.add(next, target);
  }
}

}  // namespace

// Up along x = loc.x and right along y = loc.y (from the tile at loc).
void EstimatePlane::relax_up_right(VertexTable& vx, MagicHeap& heap, std::uint32_t v, Index t_loc) const {
  const db::Point loc = vx.points[v];
  if (left(t_loc) == loc.x) {
    const Index t_left = next_left(t_loc, loc.y);
    const db::Coord y_above = std::min(top(t_left), top(t_loc));
    if (y_above <= kMaxFinite) {
      relax(vx, heap, v, {loc.x, y_above}, std::min(tiles_[t_loc].v, tiles_[t_left].v), Cost{y_above} - loc.y);
    }
  }
  if (bottom(t_loc) == loc.y) {
    const Index t_below = next_down(t_loc, loc.x);
    const db::Coord x_right = std::min(right(t_below), right(t_loc));
    if (x_right <= kMaxFinite) {
      relax(vx, heap, v, {x_right, loc.y}, std::min(tiles_[t_loc].h, tiles_[t_below].h), Cost{x_right} - loc.x);
    }
  }
}

// Down and left (from the tile at loc - (1,1)).
void EstimatePlane::relax_down_left(VertexTable& vx, MagicHeap& heap, std::uint32_t v, Index t_loc) const {
  const db::Point loc = vx.points[v];
  const Index t_ll = locate({loc.x - 1, loc.y - 1}, t_loc);
  if (right(t_ll) == loc.x) {
    const Index t_right = next_right(t_ll, loc.y - 1);
    const db::Coord y_below = std::max(bottom(t_right), bottom(t_ll));
    if (y_below >= kMinFinite) {
      relax(vx, heap, v, {loc.x, y_below}, std::min(tiles_[t_ll].v, tiles_[t_right].v), Cost{loc.y} - y_below);
    }
  }
  if (top(t_ll) == loc.y) {
    const Index t_above = next_up(t_ll, loc.x - 1);
    const db::Coord x_left = std::max(left(t_above), left(t_ll));
    if (x_left >= kMinFinite) {
      relax(vx, heap, v, {x_left, loc.y}, std::min(tiles_[t_ll].h, tiles_[t_above].h), Cost{loc.x} - x_left);
    }
  }
}

void EstimatePlane::dijkstra(const db::Rect& bounds) {
  VertexTable vx;
  MagicHeap heap(false);
  for (Index i = 4; i < tiles_.size(); ++i) {
    const db::Rect r{left(i), bottom(i), right(i), top(i)};
    if (tiles_[i].type == kEstDest && db::overlap(r, bounds)) {
      const std::uint32_t v = vx.id({r.x0, r.y0});
      vx.cost[v] = 0;
      heap.add(0, v);
    }
  }
  while (const auto top_entry = heap.remove_top()) {
    const std::uint32_t v = top_entry->id;
    if (vx.done[v]) {
      continue;
    }
    vx.done[v] = true;
    if (vx.cost[v] == kCostMax) {
      continue;
    }
    const Index t_loc = locate(vx.points[v], hint_);
    relax_up_right(vx, heap, v, t_loc);
    relax_down_left(vx, heap, v, t_loc);
  }
  vertex_costs_.clear();
  vertex_costs_.reserve(vx.points.size());
  for (const auto& [key, id] : vx.index) {
    vertex_costs_.emplace_back(db::Point{key.first, key.second}, vx.cost[id]);
  }
}

// --- Estimators -----------------------------------------------------------------

namespace {

Cost vertex_cost(const std::vector<std::pair<db::Point, Cost>>& costs, db::Point p) {
  const auto it = std::lower_bound(costs.begin(), costs.end(), p, [](const auto& entry, db::Point q) {
    return entry.first.x != q.x ? entry.first.x < q.x : entry.first.y < q.y;
  });
  return it != costs.end() && it->first == p ? it->second : kCostMax;
}

void prepend(std::vector<Estimator>& list, const Estimator& e) {
  list.insert(list.begin(), e);
}

}  // namespace

// mzBuildCornerEstimators: LL, LR, UR, UL, each prepended.
void EstimatePlane::build_corner_estimators(Index t) {
  ETile& e = tiles_[t];
  const db::Coord x0 = left(t);
  const db::Coord y0 = bottom(t);
  const db::Coord x1 = right(t);
  const db::Coord y1 = top(t);
  const auto add = [&](db::Coord x, db::Coord y) {
    prepend(e.est, Estimator{x, y, vertex_cost(vertex_costs_, {x, y}), e.h, e.v});
  };
  if (finite(x0) && finite(y0)) {
    add(x0, y0);
  }
  if (finite(x1) && finite(y0)) {
    add(x1, y0);
  }
  if (finite(x1) && finite(y1)) {
    add(x1, y1);
  }
  if (finite(x0) && finite(y1)) {
    add(x0, y1);
  }
}

// One straight-shot estimator toward EST_DEST tile `solid` (dir 0 right,
// 1 left, 2 up, 3 down), with Magic's signs (Q-LEGACY-96 replicate).
void EstimatePlane::add_shot(Index t, Index solid, int dir) {
  ETile& e = tiles_[t];
  const bool horizontal = dir < 2;
  const int rate = horizontal ? e.h : e.v;
  Cost distance = 0;
  Estimator est;
  switch (dir) {
    case 0:
      distance = Cost{left(solid)} - right(t);
      est.x0 = right(t);
      break;
    case 1:
      distance = Cost{right(solid)} - left(t);
      est.x0 = left(t);
      break;
    case 2:
      distance = Cost{bottom(solid)} - top(t);
      est.y0 = top(t);
      break;
    default:
      distance = Cost{top(solid)} - bottom(t);
      est.y0 = bottom(t);
      break;
  }
  est.cost0 = rate == kIntMax ? kCostMax : sat_mul(distance, rate);
  est.h_cost = horizontal ? e.h : 0;
  est.v_cost = horizontal ? 0 : e.v;
  prepend(e.est, est);
}

// mzBuildStraightShotEstimators: right (TR chain), left (BL), up (RT),
// down (LB).
void EstimatePlane::build_straight_shots(Index t) {
  const auto chain = [&](Index (ETile::*next), Index stop) {
    Index s = t;
    while (is_space(s) && s != stop) {
      s = tiles_[s].*next;
    }
    return s;
  };
  const Index ends[4] = {chain(&ETile::tr, kRightSentinel), chain(&ETile::bl, kLeftSentinel),
                         chain(&ETile::rt, kTopSentinel), chain(&ETile::lb, kBottomSentinel)};
  for (int dir = 0; dir < 4; ++dir) {
    if (!tiles_[ends[dir]].sentinel && tiles_[ends[dir]].type == kEstDest) {
      add_shot(t, ends[dir], dir);
    }
  }
}

bool always_as_good(const Estimator& e1, Estimator& e2, const db::Rect& r) {
  if (e1.cost0 > e2.cost0) {
    return false;
  }
  if (e2.h_cost == 0) {
    e2.x0 = abs_diff(r.x0, e1.x0) > abs_diff(r.x1, e1.x0) ? r.x0 : r.x1;
  }
  if (e2.v_cost == 0) {
    e2.y0 = abs_diff(r.y0, e1.y0) > abs_diff(r.y1, e1.y0) ? r.y0 : r.y1;
  }
  if (e1.h_cost == kIntMax || e1.v_cost == kIntMax) {
    return false;
  }
  const Cost cost = sat_add(sat_add(sat_mul(e1.h_cost, abs_diff(e2.x0, e1.x0)), sat_mul(e1.v_cost, abs_diff(e2.y0, e1.y0))),
                            e1.cost0);
  return cost <= e2.cost0;
}

// mzTrimEstimatesFunc: an estimator is dropped when a kept one or a later
// one is always as good; kept ones are prepended to the new list.
void EstimatePlane::trim(Index t) {
  ETile& tile = tiles_[t];
  const db::Rect r{left(t), bottom(t), right(t), top(t)};
  std::vector<Estimator> kept;
  for (std::size_t i = 0; i < tile.est.size(); ++i) {
    Estimator& e = tile.est[i];
    bool found = false;
    for (std::size_t k = 0; k < kept.size() && !found; ++k) {
      found = always_as_good(kept[k], e, r);
    }
    for (std::size_t k = i + 1; k < tile.est.size() && !found; ++k) {
      found = always_as_good(tile.est[k], e, r);
    }
    if (!found) {
      prepend(kept, e);
    }
  }
  tile.est = std::move(kept);
}

// --- Build and query --------------------------------------------------------------

void EstimatePlane::build(const StripPlane& painted, int space_h, int space_v, const db::Rect& bounds) {
  solids_.clear();
  load(painted);
  // Each solid's four corners, the solids in reverse enumeration order
  // (Magic prepends them to its list).
  const std::vector<Index> solids = solids_;
  for (auto it = solids.rbegin(); it != solids.rend(); ++it) {
    const Index s = *it;
    const db::Coord x0 = left(s);
    const db::Coord y0 = bottom(s);
    const db::Coord x1 = right(s);
    const db::Coord y1 = top(s);
    split_at({x0, y0});
    split_at({x0, y1});
    split_at({x1, y1});
    split_at({x1, y0});
  }
  assign_costs(space_h, space_v);
  dijkstra(bounds);
  for (Index t = 4; t < tiles_.size(); ++t) {
    build_corner_estimators(t);
    build_straight_shots(t);
  }
  for (Index t = 4; t < tiles_.size(); ++t) {
    trim(t);
  }
}

Cost EstimatePlane::estimate(db::Point p) const {
  hint_ = locate(p, hint_);
  Cost best = kCostMax;
  for (const Estimator& e : tiles_[hint_].est) {
    if (e.h_cost == kIntMax || e.v_cost == kIntMax) {
      continue;
    }
    const Cost cost =
        sat_add(sat_add(sat_mul(e.h_cost, abs_diff(p.x, e.x0)), sat_mul(e.v_cost, abs_diff(p.y, e.y0))), e.cost0);
    best = std::min(best, cost);
  }
  return best;
}

// DBSrPaintArea's walk (database/DBtiles.c:540-640): the tile after `tp`,
// moving right when the right neighbour starts in `rect`, else back.
EstimatePlane::Index EstimatePlane::walk_step(Index tp, const db::Rect& rect) const noexcept {
  Index next = tiles_[tp].tr;
  if (left(next) < rect.x1) {
    while (bottom(next) >= rect.y1) {
      next = tiles_[next].lb;
    }
    if (bottom(next) >= bottom(tp) || bottom(tp) <= rect.y0) {
      return next;
    }
  }
  return walk_back(tp, rect);
}

// The leftward return of DBSrPaintArea's walk; kNoTile ends it.
EstimatePlane::Index EstimatePlane::walk_back(Index tp, const db::Rect& rect) const noexcept {
  while (left(tp) > rect.x0) {
    if (bottom(tp) <= rect.y0) {
      return kNoTile;
    }
    const Index below = tiles_[tp].lb;
    tp = tiles_[tp].bl;
    if (bottom(below) >= bottom(tp) || bottom(tp) <= rect.y0) {
      return below;
    }
  }
  for (tp = tiles_[tp].lb; right(tp) <= rect.x0; tp = tiles_[tp].tr) {
  }
  return top(tp) > rect.y0 ? tp : kNoTile;
}

// DBSrPaintArea's walk (database/DBtiles.c:540-640) over TiPlaneRect.
std::vector<maze::EstimateTile> EstimatePlane::tiles() const {
  std::vector<maze::EstimateTile> out;
  const db::Rect rect = db::whole_plane();
  Index tp = locate({rect.x0, rect.y1 - 1}, hint_);
  while (tp != kNoTile && top(tp) > rect.y0) {
    out.push_back(maze::EstimateTile{{left(tp), bottom(tp), right(tp), top(tp)}, tiles_[tp].type, tiles_[tp].h,
                                     tiles_[tp].v, tiles_[tp].est});
    tp = walk_step(tp, rect);
  }
  return out;
}

std::size_t EstimatePlane::bytes() const noexcept {
  std::size_t total = tiles_.capacity() * sizeof(ETile) + vertex_costs_.capacity() * sizeof(vertex_costs_[0]);
  for (const ETile& t : tiles_) {
    total += t.est.capacity() * sizeof(Estimator);
  }
  return total;
}

}  // namespace hefesto::route::maze::detail
