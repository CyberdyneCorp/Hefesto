// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The walled-in destination check (capability router-maze "Maze search
// safety and limits"; proposed Q-LEGACY-130, the standing rule: hangs are
// fixed in both modes).
//
// Magic's estimate plane sees subcells and fences only, so a destination
// walled in by mask data still has a finite estimate and the bloom search
// never ends: the lazy blockage bounds grow outward about once per bloom
// and every new bounds edge is a new interesting point. Before the first
// bloom the engine floods the blockage planes from the destination areas:
// the tiles of every active route layer's horizontal-strip blockage plane
// that are not blocked, joined where they touch and, through every active
// contact, across layers where the contact's own plane is not blocked.
// That is a superset of what the search can reach. When the flood stays
// inside the blockage generated so far and holds no initial path point,
// no path can complete and the search ends as an exhausted search does
// (`Route failure`). A flood that reaches ungenerated area or a start is
// inconclusive and the search runs as before, so routes that can complete
// are unchanged.
//
// Owner: MZ.

#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "route/maze/engine.hpp"

namespace hefesto::route::maze::detail {

namespace {

// Every blockage label a path can stand on.
tech::TypeMask passable() {
  tech::TypeMask m = tech::TypeMask::all();
  m.clear_type(kBlocked);
  return m;
}

// Whether point `p` lies in `r` or on its edge.
bool holds(const db::Rect& r, db::Point p) noexcept {
  return p.x >= r.x0 && p.x <= r.x1 && p.y >= r.y0 && p.y <= r.y1;
}

}  // namespace

class EnclosureFlood {
 public:
  explicit EnclosureFlood(const Engine& e) : e_(e), passable_(passable()) {}

  /// True when the destination's reach is shut in (see the file comment).
  bool run() {
    if (!seed()) {
      return false;
    }
    while (!todo_.empty()) {
      const auto [layer, tile] = todo_.back();
      todo_.pop_back();
      if (!visit(layer, tile)) {
        return false;
      }
    }
    return true;
  }

 private:
  using Key = std::tuple<std::size_t, db::Coord, db::Coord>;

  // The destination-area tiles of the active layers within the generated
  // blockage. False when there are none (nothing to decide).
  bool seed() {
    const db::Rect generated = e_.h_bounds_.bounding_box();
    if (generated.is_null()) {
      return false;
    }
    tech::TypeMask dest;
    dest.set(kDestArea);
    for (const std::size_t li : e_.active_layers_) {
      e_.layer_type(li).h.enumerate(generated, dest, [&](const StripTile& t) {
        push(li, t);
        return true;
      });
    }
    return !todo_.empty();
  }

  void push(std::size_t layer, const StripTile& t) {
    if (seen_.insert(Key{layer, t.r.x0, t.r.y0}).second) {
      todo_.emplace_back(layer, t);
    }
  }

  // False when the tile leaves the generated blockage or holds a start.
  bool visit(std::size_t layer, const StripTile& t) {
    if (outside_generated(t.r) || holds_start(layer, t.r)) {
      return false;
    }
    e_.layer_type(layer).h.enumerate(db::expand(t.r, 1), passable_, [&](const StripTile& n) {
      push(layer, n);
      return true;
    });
    for (const std::size_t ci : e_.layers_[layer].contacts) {
      cross_contact(ci, layer, t);
    }
    return true;
  }

  // The tiles of the contact's other layer under the places over `t`
  // where the contact's own plane is not blocked.
  void cross_contact(std::size_t ci, std::size_t layer, const StripTile& t) {
    const std::size_t other = e_.other_layer(ci, layer);
    if (!e_.contact_type(ci).active || !e_.layer_active(other)) {
      return;
    }
    std::vector<db::Rect> places;
    e_.contact_type(ci).h.enumerate(t.r, passable_, [&](const StripTile& c) {
      places.push_back(clip(c.r, t.r));
      return true;
    });
    for (const db::Rect& r : places) {
      e_.layer_type(other).h.enumerate(db::expand(r, 1), passable_, [&](const StripTile& n) {
        push(other, n);
        return true;
      });
    }
  }

  [[nodiscard]] bool outside_generated(const db::Rect& r) const {
    tech::TypeMask not_generated = tech::TypeMask::all();
    not_generated.clear_type(kInBounds);
    bool outside = false;
    e_.h_bounds_.enumerate(r, not_generated, [&](const StripTile&) {
      outside = true;
      return false;
    });
    return outside;
  }

  // Whether a path record of the layer (the initial paths: the check runs
  // before the first bloom) lies in or on `r`.
  [[nodiscard]] bool holds_start(std::size_t layer, const db::Rect& r) const {
    for (const Path& p : e_.paths_) {
      if (p.layer == layer && holds(r, p.point)) {
        return true;
      }
    }
    return false;
  }

  const Engine& e_;
  tech::TypeMask passable_;
  std::set<Key> seen_;
  std::vector<std::pair<std::size_t, StripTile>> todo_;
};

bool Engine::destination_enclosed() const {
  return EnclosureFlood(*this).run();
}

}  // namespace hefesto::route::maze::detail
