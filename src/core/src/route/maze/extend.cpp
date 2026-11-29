// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Straight extension to the next interesting point, the four directions
// from one template (capability router-maze "Interesting points",
// "Segment cost model", "Lazy blockage generation" rule (d)).
//
// The template works in the direction's own axes: `a` along the move, `c`
// across it. Horizontal moves read the layers' vertical-strip planes and
// vertical moves the horizontal-strip ones; contact planes are read in
// horizontal-strip form in every direction (Q-LEGACY-94 replicate). The
// upward instance keeps Magic's unconditional end point behind the
// Q-LEGACY-87 branch point.
// (Magic ref: mzrouter/mzXtndRght.c, mzXtndLeft.c, mzXtndUp.c,
// mzXtndDown.c)
//
// Owner: MZ.

#include <algorithm>
#include <array>

#include "route/maze/branch_points.hpp"
#include "route/maze/engine.hpp"

namespace hefesto::route::maze::detail {

template <bool H, bool P>
class DirExtender {
 public:
  DirExtender(Engine& e, PathId id) : e_(e), id_(id), path_(e.paths_[id]), org_(path_.point) {}

  void run() {
    const StripTile limit = (H ? e_.h_bounds_ : e_.v_bounds_).at(org_);
    pnew_ = P ? hi_a(limit.r) : lo_a(limit.r);
    reasons_ = kRcBounds;
    const Phase phase = current_layer();
    if (phase == Phase::stop) {
      return;
    }
    if (phase == Phase::prune && !other_layers()) {
      return;
    }
    if (phase == Phase::prune) {
      prune_fixed_planes();
    }
    finish();
  }

 private:
  enum class Phase : std::uint8_t { prune, done, stop };

  // --- Axes ---------------------------------------------------------------
  static db::Coord a(db::Point p) { return H ? p.x : p.y; }
  static db::Coord c(db::Point p) { return H ? p.y : p.x; }
  static db::Coord lo_a(const db::Rect& r) { return H ? r.x0 : r.y0; }
  static db::Coord hi_a(const db::Rect& r) { return H ? r.x1 : r.y1; }
  static db::Coord lo_c(const db::Rect& r) { return H ? r.y0 : r.x0; }
  static db::Coord hi_c(const db::Rect& r) { return H ? r.y1 : r.x1; }
  static db::Point make(db::Coord along, db::Coord across) {
    return H ? db::Point{along, across} : db::Point{across, along};
  }
  static constexpr db::Coord kStep = P ? 1 : -1;

  [[nodiscard]] const StripPlane& block_plane(std::size_t layer) const {
    return H ? e_.layer_type(layer).v : e_.layer_type(layer).h;
  }
  // NEXT_TILE_RIGHT/LEFT/UP/DOWN at the path's cross coordinate.
  [[nodiscard]] static StripTile forward(const StripPlane& plane, const StripTile& t, db::Coord across) {
    return plane.at(make(P ? hi_a(t.r) : lo_a(t.r) - 1, across));
  }
  // PRUNE_TO_MIN (positive directions) or PRUNE_TO_MAX.
  void prune(db::Coord x, std::uint32_t reason) {
    if (P ? x < pnew_ : x > pnew_) {
      pnew_ = x;
      reasons_ = reason;
    } else if (x == pnew_) {
      reasons_ |= reason;
    }
  }
  static bool open(tech::TileType t) { return t == kFree || t == kSameNode; }

  // --- Lazy generation until the blockage tile at the origin is covered --
  enum class Cover : std::uint8_t { covered, abandon, interrupted };

  [[nodiscard]] bool ahead(const StripTile& bounds, const StripTile& here) const {
    const db::Rect& box = e_.cell_bbox_;
    return P ? lo_a(bounds.r) <= hi_a(here.r) && lo_a(bounds.r) <= hi_a(box)
             : hi_a(bounds.r) >= lo_a(here.r) && hi_a(bounds.r) >= lo_a(box);
  }
  [[nodiscard]] db::Coord near_a(const StripTile& bounds) const {
    return P ? std::max(lo_a(bounds.r), a(org_)) : std::min(hi_a(bounds.r), a(org_));
  }

  // One pass over the bounds tiles ahead; true when a generation ran.
  bool generate_once(const StripTile& here, Cover& out) {
    const StripPlane& cover = H ? e_.v_bounds_ : e_.h_bounds_;
    const db::Rect& box = e_.cell_bbox_;
    for (StripTile bt = cover.at(org_); ahead(bt, here); bt = forward(cover, bt, c(org_))) {
      if (bt.type == kFree) {
        out = Cover::abandon;
        return false;
      }
      db::Coord across = 0;
      if (hi_c(bt.r) <= hi_c(here.r) && hi_c(bt.r) <= hi_c(box)) {
        across = hi_c(bt.r);
      } else if (lo_c(bt.r) >= lo_c(here.r) && lo_c(bt.r) >= lo_c(box)) {
        across = lo_c(bt.r);
      } else {
        continue;
      }
      e_.extend_bounds(make(near_a(bt), across));
      out = e_.interrupted() ? Cover::interrupted : Cover::covered;
      return out == Cover::covered;
    }
    out = Cover::covered;
    return false;
  }

  Cover ensure_covered(std::size_t layer, StripTile& here) {
    while (true) {
      here = block_plane(layer).at(org_);
      Cover out = Cover::covered;
      if (!generate_once(here, out)) {
        return out;
      }
    }
  }

  // --- The current layer --------------------------------------------------
  static constexpr tech::TileType kEntryWalk = H ? (P ? kLeftWalk : kRightWalk) : (P ? kBottomWalk : kTopWalk);

  Phase enter(tech::TileType ntype) {
    std::uint32_t reason = 0;
    if (ntype == kEntryWalk) {
      reason = kRcWalk;
    } else if (ntype == kAboveLrWalk || ntype == kBelowLrWalk) {
      reason = kRcWalkLrc;
    } else if (ntype == kAboveUdWalk || ntype == kBelowUdWalk) {
      reason = kRcWalkUdc;
    } else if (ntype == kDestArea) {
      reason = kRcDone;
    } else {
      return Phase::stop;
    }
    pnew_ = a(org_) + kStep;
    reasons_ = reason;
    return Phase::done;
  }

  [[nodiscard]] bool touching(const StripTile& here, const StripTile& next) const {
    return P ? lo_a(next.r) == a(org_) + kStep : lo_a(here.r) == a(org_);
  }
  [[nodiscard]] bool constricting(const StripTile& here, const StripTile& next) const {
    const bool narrows = hi_c(next.r) < hi_c(here.r) || lo_c(next.r) > lo_c(here.r);
    return narrows && (P ? hi_a(here.r) - 1 > a(org_) : lo_a(here.r) < a(org_));
  }
  // The far end of this tile (blocked or constricting next tile).
  [[nodiscard]] static db::Coord before(const StripTile& here, const StripTile& next) {
    return P ? lo_a(next.r) - 1 : lo_a(here.r);
  }
  // Just inside the next tile.
  [[nodiscard]] static db::Coord inside(const StripTile& here, const StripTile& next) {
    return P ? lo_a(next.r) : lo_a(here.r) - 1;
  }

  Phase current_layer() {
    StripTile here;
    const Cover cover = ensure_covered(path_.layer, here);
    if (cover == Cover::interrupted) {
      return Phase::stop;
    }
    if (cover == Cover::abandon) {
      return Phase::prune;
    }
    const StripTile next = forward(block_plane(path_.layer), here, c(org_));
    if (!open(next.type)) {
      if (touching(here, next)) {
        return enter(next.type);
      }
      prune(before(here, next), kRcJog);
    } else if (constricting(here, next)) {
      prune(before(here, next), kRcJog);
    } else {
      prune(inside(here, next), kRcJog);
      if constexpr (!H && P) {
        pnew_ = maze::extend_up_end_point(e_.magic_compat_, pnew_, lo_a(next.r));
      }
    }
    return Phase::prune;
  }

  // --- The other active layers (alignment with their blockage) -----------
  // Returns false when interrupted.
  bool other_layer(std::size_t layer) {
    if (!open(block_plane(layer).type_at(org_))) {
      return true;
    }
    StripTile here;
    const Cover cover = ensure_covered(layer, here);
    if (cover != Cover::covered) {
      return cover != Cover::interrupted;
    }
    const StripTile next = forward(block_plane(layer), here, c(org_));
    if (!open(next.type)) {
      if (!touching(here, next)) {
        prune(before(here, next), kRcAlignOther);
      }
    } else if (constricting(here, next)) {
      prune(before(here, next), kRcAlignOther);
    } else {
      prune(inside(here, next), kRcAlignOther);
    }
    return true;
  }

  bool other_layers() {
    for (const std::size_t layer : e_.active_layers_) {
      if (layer != path_.layer && !other_layer(layer)) {
        return false;
      }
    }
    return true;
  }

  // --- Alignment, hint, rotate and contact planes ------------------------
  void prune_alignment() {
    const NumberLine& line = H ? e_.x_align_ : e_.y_align_;
    const std::size_t i = line.containing(a(org_));
    if constexpr (P) {
      prune(line.at(i + 1), kRcAlignGoal);
    } else {
      const db::Coord v = line.at(i) == a(org_) && i > 0 ? line.at(i - 1) : line.at(i);
      prune(v, kRcAlignGoal);
    }
  }

  // A free tile at the step point: its near edge if it starts ahead, else
  // its far end.
  void prune_span(const StripTile& t, std::uint32_t before_reason, std::uint32_t inside_reason) {
    if (P ? lo_a(t.r) > a(org_) : hi_a(t.r) - 1 < a(org_)) {
      prune(P ? lo_a(t.r) : hi_a(t.r) - 1, before_reason);
    } else {
      prune(P ? hi_a(t.r) - 1 : lo_a(t.r), inside_reason);
    }
  }

  void prune_fixed_planes() {
    const db::Point step = make(a(org_) + kStep, c(org_));
    prune_alignment();
    const StripPlane& hint = H ? e_.v_hint_ : e_.h_hint_;
    prune(P ? hi_a(hint.at(org_).r) : lo_a(hint.at(step).r), kRcHint);
    const StripPlane& rotate = H ? e_.v_rotate_ : e_.h_rotate_;
    prune_span(rotate.at(step), kRcRotBefore, kRcRotInside);
    for (const std::size_t ci : e_.layers_[path_.layer].contacts) {
      const StripTile t = e_.contact_type(ci).h.at(step);
      if (open(t.type)) {
        prune_span(t, kRcContact, kRcContact);
      } else {
        prune(P ? hi_a(t.r) : lo_a(t.r) - 1, kRcContact);
        overroute_ = overroute_ || t.type == kBlocked;
      }
    }
  }

  // --- Extend code, cost and the new point --------------------------------
  // A walk or the destination ends the extension with a walk code.
  [[nodiscard]] std::uint32_t terminal_code() const {
    constexpr std::uint32_t kWalk = H ? (P ? kEcWalkRight : kEcWalkLeft) : (P ? kEcWalkUp : kEcWalkDown);
    if ((reasons_ & kRcWalk) != 0) {
      return kWalk;
    }
    if ((reasons_ & kRcWalkLrc) != 0) {
      return kEcWalkLrContact;
    }
    return (reasons_ & kRcWalkUdc) != 0 ? kEcWalkUdContact : kEcComplete;
  }

  [[nodiscard]] std::uint32_t extend_code() const {
    constexpr std::uint32_t kStraight = H ? (P ? kEcRight : kEcLeft) : (P ? kEcUp : kEcDown);
    constexpr std::uint32_t kAcross = H ? (kEcUp | kEcDown) : (kEcRight | kEcLeft);
    if ((reasons_ & (kRcWalk | kRcWalkLrc | kRcWalkUdc | kRcDone)) != 0) {
      return terminal_code();
    }
    std::uint32_t code = kStraight;
    if ((reasons_ & (kRcAlignOther | kRcContact | kRcAlignGoal | kRcHint | kRcRotInside)) != 0) {
      code |= kEcUdContacts | kEcLrContacts;
    }
    if ((reasons_ & (kRcJog | kRcAlignGoal | kRcHint | kRcRotInside)) != 0) {
      code |= kAcross;
    }
    return code;
  }

  [[nodiscard]] Cost segment_cost(db::Point to) const {
    const EngineLayer& l = e_.layers_[path_.layer];
    const bool rotated = (H ? e_.v_rotate_ : e_.h_rotate_).type_at(org_) != kFree;
    const int along = H ? l.h_cost : l.v_cost;
    const int other = H ? l.v_cost : l.h_cost;
    const int rate = rotated ? other : (overroute_ ? l.over_cost : along);
    const db::Coord lo = std::min(a(org_), a(to));
    const db::Coord hi = std::max(a(org_), a(to));
    const Cost seg = sat_mul(Cost{hi} - lo, rate);
    return sat_add(seg, e_.hint_cost(path_.layer, make(lo, c(org_)), hi, H));
  }

  void finish() {
    const std::uint32_t code = extend_code();
    const db::Point to = make(pnew_, c(org_));
    // Ending inside the node zeroes the cost so far (Q-LEGACY-86).
    if (block_plane(path_.layer).type_at(to) == kSameNode &&
        (path_.back == kNoPath || e_.paths_[path_.back].cost == 0)) {
      e_.paths_[id_].cost = 0;
    }
    e_.add_point(id_, to, path_.layer, H ? 'H' : 'V', code, segment_cost(to));
  }

  Engine& e_;
  PathId id_;
  Path path_;
  db::Point org_;
  db::Coord pnew_ = 0;
  std::uint32_t reasons_ = 0;
  bool overroute_ = false;
};

template <bool Horizontal, bool Positive>
void Engine::extend(PathId path) {
  DirExtender<Horizontal, Positive>(*this, path).run();
}

template void Engine::extend<true, true>(PathId);
template void Engine::extend<true, false>(PathId);
template void Engine::extend<false, true>(PathId);
template void Engine::extend<false, false>(PathId);

namespace {

// The distance from `low` to the nearest magnet edge beside the non-magnet
// tile `tp` (0 when neither neighbour is magnet): up/down for horizontal
// moves (RT, LB), right/left for vertical moves (TR, BL).
db::Coord magnet_distance(const StripPlane& plane, const StripTile& tp, db::Point low, bool horizontal) {
  const bool hi_magnet = (horizontal ? plane.rt(tp) : plane.tr(tp)).type == kHint;
  const bool lo_magnet = (horizontal ? plane.lb(tp) : plane.bl(tp)).type == kHint;
  const db::Coord up = hi_magnet ? (horizontal ? tp.r.y1 - low.y : tp.r.x1 - low.x) : -1;
  const db::Coord down = lo_magnet ? (horizontal ? low.y - tp.r.y0 : low.x - tp.r.x0) : -1;
  if (up >= 0 && down >= 0) {
    return std::min(up, down);
  }
  return std::max({up, down, db::Coord{0}});
}

}  // namespace

// The cost of paralleling the nearest magnet edge along [lo, hi) of a move
// (vertical-strip magnet plane for horizontal moves).
Cost Engine::hint_cost(std::size_t layer, db::Point lo, db::Coord hi, bool horizontal) const {
  const StripPlane& plane = horizontal ? v_hint_ : h_hint_;
  const int rate = layers_[layer].hint_cost;
  Cost total = 0;
  db::Point low = lo;
  db::Coord& along = horizontal ? low.x : low.y;
  while (along < hi) {
    const StripTile tp = plane.at(low);
    const db::Coord tile_hi = horizontal ? tp.r.x1 : tp.r.y1;
    const db::Coord delta = tp.type == kHint ? 0 : magnet_distance(plane, tp, low, horizontal);
    if (delta > 0) {
      const Cost run = Cost{std::min(tile_hi, hi)} - along;
      total = sat_add(total, sat_mul(sat_mul(run, rate), delta));
    }
    along = tile_hi;
  }
  return total;
}

}  // namespace hefesto::route::maze::detail
