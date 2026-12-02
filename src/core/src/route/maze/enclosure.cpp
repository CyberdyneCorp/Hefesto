// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The walled-in destination check (capability router-maze "Maze search
// safety and limits"; Q-LEGACY-130, the standing rule: hangs are
// fixed in both modes).
//
// Magic's estimate plane sees subcells and fences only, so a destination
// walled in by mask data still has a finite estimate and the bloom search
// never ends: the lazy blockage bounds grow outward about once per bloom
// and every new bounds edge is a new interesting point. The check floods
// the blockage planes from the destination areas: the tiles of every
// active route layer's horizontal-strip blockage plane that are not
// blocked, inside the routing bounds, joined where they touch and, through
// every active contact, across layers where the contact's own plane is not
// blocked. That is a superset of what the search can reach. A flood that
// holds no initial path point proves that no path can complete, and the
// search ends as an exhausted search does (`Route failure`). A flood that
// holds one is open: the search runs as before and the check never runs
// again, so routes that can complete are unchanged.
//
// The first check runs before the first bloom over the blockage generated
// so far. When the flood reaches ungenerated area it gives no answer, and
// the check runs again after 1024 blooms and then each time the bloom count
// doubles, on a copy of the blockage planes that it generates over the
// flood's frontier as it goes (clipped to the routing bounds, so it ends).
// The search's own planes are never generated early: its blockage, bounds
// edges and so its paths stay those of Magic. That later check gives no
// answer only when it is cancelled or the copy would pass the search-
// memory limit; the search then ends at that limit as before.
//
// Owner: MZ.

#include <algorithm>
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

// Blooms before the first check that generates blockage.
constexpr std::int64_t kFirstGeneratingCheck = 1024;

}  // namespace

class EnclosureFlood {
 public:
  /// `planes`: the engine whose blockage is flooded; `generator`: the same
  /// engine when the flood may generate blockage over its frontier, else
  /// null. `owner`: the searching engine (its initial path records).
  EnclosureFlood(const Engine& owner, const Engine& planes, Engine* generator)
      : owner_(owner), e_(planes), gen_(generator), passable_(passable()) {}

  // `enclosed` doubles as "go on" for the steps below.
  Reach run() {
    if (!seed()) {
      return Reach::open;  // no destination area: nothing to decide, ever
    }
    while (!todo_.empty()) {
      const auto [layer, tile] = todo_.back();
      todo_.pop_back();
      const Reach r = visit(layer, tile);
      if (r != Reach::enclosed) {
        return r;
      }
    }
    return Reach::enclosed;
  }

 private:
  using Key = std::tuple<std::size_t, db::Coord, db::Coord, db::Coord, db::Coord>;

  static Key key(std::size_t layer, const db::Rect& r) { return Key{layer, r.x0, r.y0, r.x1, r.y1}; }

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

  // Queues a tile once; tiles wholly outside the routing bounds are walls.
  void push(std::size_t layer, const StripTile& t) {
    if (clip(t.r, e_.bounds_).is_null()) {
      return;
    }
    if (seen_.insert(key(layer, t.r)).second) {
      todo_.emplace_back(layer, t);
    }
  }

  // `enclosed` to go on, `open` when the tile holds a start, `unknown`
  // when it leaves the generated blockage and none can be generated.
  Reach visit(std::size_t layer, const StripTile& t) {
    const db::Rect area = clip(t.r, e_.bounds_);
    if (outside_generated(area)) {
      return generate(layer, t, area);
    }
    if (holds_start(layer, area)) {
      return Reach::open;
    }
    e_.layer_type(layer).h.enumerate(db::expand(t.r, 1), passable_, [&](const StripTile& n) {
      push(layer, n);
      return true;
    });
    for (const std::size_t ci : e_.layers_[layer].contacts) {
      cross_contact(ci, layer, t);
    }
    return Reach::enclosed;
  }

  // Generates the blockage under a frontier tile and queues the tile's
  // area again at its new shapes.
  Reach generate(std::size_t layer, const StripTile& t, const db::Rect& area) {
    if (gen_ == nullptr) {
      return Reach::unknown;
    }
    gen_->extend_bounds(area);
    if (gen_->interrupted() || over_budget()) {
      return Reach::unknown;
    }
    seen_.erase(key(layer, t.r));
    e_.layer_type(layer).h.enumerate(t.r, passable_, [&](const StripTile& n) {
      push(layer, n);
      return true;
    });
    return Reach::enclosed;
  }

  // The copy's planes and the search's memory together pass the limit.
  [[nodiscard]] bool over_budget() const {
    const std::size_t limit = owner_.req_.controls.search_memory_limit;
    return limit != 0 && gen_->plane_bytes_ + owner_.result_.stats.memory_peak > limit;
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

  // Whether an initial path record of the layer lies in or on `r`. Every
  // later path is reached from one through passable tiles, so the initial
  // ones decide.
  [[nodiscard]] bool holds_start(std::size_t layer, const db::Rect& r) const {
    const std::size_t n = std::min(owner_.initial_paths_, owner_.paths_.size());
    for (std::size_t i = 0; i < n; ++i) {
      const Path& p = owner_.paths_[i];
      if (p.layer == layer && holds(r, p.point)) {
        return true;
      }
    }
    return false;
  }

  const Engine& owner_;
  const Engine& e_;
  Engine* gen_;
  tech::TypeMask passable_;
  std::set<Key> seen_;
  std::vector<std::pair<std::size_t, StripTile>> todo_;
};

Engine::Engine(const Engine& owner, BlockageCopy)
    : req_(owner.req_),
      tech_(owner.tech_),
      magic_compat_(owner.magic_compat_),
      types_(owner.types_),
      layers_(owner.layers_),
      contacts_(owner.contacts_),
      active_layers_(owner.active_layers_),
      active_types_(owner.active_types_),
      context_radius_(owner.context_radius_),
      max_walk_(owner.max_walk_),
      bounds_increment_(owner.bounds_increment_),
      bounds_(owner.bounds_),
      cell_bbox_(owner.cell_bbox_),
      inside_fence_(owner.inside_fence_),
      h_bounds_(owner.h_bounds_),
      v_bounds_(owner.v_bounds_),
      h_fence_(owner.h_fence_),
      dest_planes_(owner.dest_planes_),
      dest_plane_order_(owner.dest_plane_order_),
      dest_uses_(owner.dest_uses_),
      plane_bytes_(owner.plane_bytes_) {}

Reach Engine::destination_reach(bool generate) const {
  if (!generate) {
    return EnclosureFlood(*this, *this, nullptr).run();
  }
  Engine copy(*this, BlockageCopy{});
  return EnclosureFlood(*this, copy, &copy).run();
}

// Runs the check when it is due (see the file comment).
void Engine::check_enclosure() {
  if (destination_open_ || blooms_ < next_enclosure_check_ || complete_.top()) {
    return;
  }
  const Reach reach = destination_reach(blooms_ > 0);
  if (reach == Reach::open) {
    destination_open_ = true;
    return;
  }
  if (reach == Reach::unknown) {
    next_enclosure_check_ = std::max(kFirstGeneratingCheck, 2 * blooms_);
    return;
  }
  if (blooms_ == 0) {
    // No path can complete. The window is the one the first selection
    // sets, so the statistics read as an exhausted search's.
    window_min_ = w_initial_min_;
    window_max_ = w_initial_max_;
  }
  result_.stats.end_reason = EndReason::enclosed;
}

}  // namespace hefesto::route::maze::detail
