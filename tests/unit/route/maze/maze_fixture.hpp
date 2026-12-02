// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared helpers of the maze-engine unit tests: the route/tech test
// technology (metal1 width 3 spacing 3, metal2 width 3 spacing 4, m2c
// width 2) with a caller-supplied `mzrouter` body, the derived `irouter`
// style, a root cell to paint into, requests, and EngineTestAccess (the
// engine's private steps for the scenario tests).
//
// Owner: MZ.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <string_view>

#include "../tech/route_tech_fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/route/maze/route.hpp"
#include "route/maze/engine.hpp"

namespace hefesto::route::maze::detail {

/// The engine's private steps, for the scenario tests.
struct EngineTestAccess {
  static void add_point(Engine& e, PathId prev, db::Point p, std::size_t layer, char orient, std::uint32_t extend,
                        Cost cost, Source source) {
    e.source_ = source;
    e.add_point(prev, p, layer, orient, extend, cost);
  }
  static Cost hint_cost(const Engine& e, std::size_t layer, db::Point lo, db::Coord hi, bool horizontal) {
    return e.hint_cost(layer, lo, hi, horizontal);
  }
  static StripPlane& h_hint(Engine& e) { return e.h_hint_; }
  static StripPlane& v_hint(Engine& e) { return e.v_hint_; }
  static StripPlane& v_rotate(Engine& e) { return e.v_rotate_; }
  static StripPlane& h_rotate(Engine& e) { return e.h_rotate_; }
  static EngineType& type(Engine& e, std::size_t i) { return e.types_[i]; }
  static NumberLine& x_align(Engine& e) { return e.x_align_; }
  static void set_bounds(Engine& e, const db::Rect& r) { e.bounds_ = r; }
  static void set_window(Engine& e, Cost min, Cost max, Cost bloom_max) {
    e.window_min_ = min;
    e.window_max_ = max;
    e.bloom_max_ = bloom_max;
  }
  static void set_initial(Engine& e, Cost estimate) {
    e.initial_estimate_ = estimate;
    e.w_initial_min_ = estimate;
    e.w_initial_max_ = sat_add(estimate, e.req_.style.window_width);
  }
  static std::vector<PathId>& straight(Engine& e) { return e.straight_stack_; }
  static std::vector<PathId>& downhill(Engine& e) { return e.downhill_stack_; }
  static std::vector<PathId>& bloom(Engine& e) { return e.bloom_stack_; }
  static std::vector<PathId>& walk(Engine& e) { return e.walk_stack_; }
  static MagicHeap& min_cost(Engine& e) { return e.min_cost_; }
  static MagicHeap& min_adj(Engine& e) { return e.min_adj_; }
  static MagicHeap& complete(Engine& e) { return e.complete_; }
  static bool select_bloom(Engine& e) { return e.select_bloom(); }
  static std::int64_t& blooms(Engine& e) { return e.blooms_; }
  static void build_estimate(Engine& e) { e.build_estimate(); }
  static void build_dest_area_blocks(Engine& e) { e.build_dest_area_blocks(); }
  static bool start_term(Engine& e, const Term& t) { return e.start_term(t); }
  static void extend_via_contacts(Engine& e, PathId id, bool lr) { e.extend_via_contacts(id, lr); }
  static void walk_straight(Engine& e, PathId id, std::uint32_t code) { e.walk_straight(id, code); }
  static const RouteResult& result(const Engine& e) { return e.result_; }
  static void h_walks(Engine& e, std::size_t rt, const StripTile& t, std::vector<Walk>& walks) {
    e.h_walks(rt, t, walks);
  }
  static void dispatch(Engine& e, PathId id, PathId prev, Source source) {
    e.source_ = source;
    const Path& p = e.paths_[id];
    e.dispatch(id, prev, p.orient, p.layer, p.togo);
  }
  static void set_source(Engine& e, Source s) { e.source_ = s; }
  static std::size_t plane_bytes(Engine& e) {
    e.account_planes();
    return e.plane_bytes_;
  }
  static constexpr std::size_t tile_bytes() { return kPlaneTileBytes; }
};

}  // namespace hefesto::route::maze::detail

namespace hefesto::route::maze::test {

using detail::Engine;
using detail::EngineTestAccess;

inline constexpr std::string_view kM1M2 =
    "style irouter\n"
    "layer m2 32 64 256 1\n"
    "layer m1 64 32 256 1\n"
    "contact m2c metal1 metal2 1024\n";

inline constexpr std::string_view kM1Only =
    "style irouter\n"
    "layer m1 64 32 256 1\n";

/// The test technology, its `irouter` style and an empty root cell.
struct MazeFixture {
  std::shared_ptr<const tech::Technology> tech;
  MazeStyle style;
  std::unique_ptr<db::CellDef> root;
  bool magic_compat = true;

  explicit MazeFixture(std::string_view mzrouter = kM1M2, bool compat = true) : magic_compat(compat) {
    diag::NullSink sink;
    tech = route::test::load_text(route::test::tech_text(mzrouter), sink, compat);
    const MazeStyles styles = route::test::derived_styles(*tech, compat);
    const MazeStyle* found = find_style(styles, "irouter");
    REQUIRE(found != nullptr);
    style = *found;
    root = std::make_unique<db::CellDef>("top", tech->plane_count());
  }

  [[nodiscard]] tech::TileType type(std::string_view name) const { return route::test::type_named(*tech, name); }

  void paint(const db::Rect& r, std::string_view type_name) {
    REQUIRE(db::paint(*root, *tech, r, type(type_name)).ok());
  }

  /// The request for the root cell; its bounding box is recomputed first,
  /// as the editor's commands do after paint (DBReComputeBbox).
  [[nodiscard]] RouteRequest request() const {
    db::recompute_bbox(*root, magic_compat);
    RouteRequest req;
    req.style = style;
    req.layout.root = root.get();
    req.layout.technology = tech.get();
    req.controls.magic_compat = magic_compat;
    return req;
  }

  /// A request from a start point to a destination rectangle on `layer`.
  [[nodiscard]] RouteRequest route_request(db::Point from, const db::Rect& to, std::string_view layer) const {
    RouteRequest req = request();
    req.starts.push_back(StartTerm{from, type(layer)});
    req.dests.push_back(DestArea{to, type(layer)});
    return req;
  }

  /// The index in Engine::route_types() of the route type on `name`.
  [[nodiscard]] std::size_t rt(const Engine& e, std::string_view name) const {
    const tech::TileType t = type(name);
    for (std::size_t i = 0; i < e.route_types().size(); ++i) {
      if (e.route_types()[i].type == t) {
        return i;
      }
    }
    FAIL("no route type " << name);
    return 0;
  }

  /// The index in Engine::layers() of the route layer on `name`.
  [[nodiscard]] std::size_t layer(const Engine& e, std::string_view name) const {
    const tech::TileType t = type(name);
    for (std::size_t i = 0; i < e.layers().size(); ++i) {
      if (e.route_types()[e.layers()[i].rt].type == t) {
        return i;
      }
    }
    FAIL("no route layer " << name);
    return 0;
  }
};

/// The paint of a result as (type, rect) pairs on the types' home planes.
inline std::vector<std::pair<tech::TileType, db::Rect>> home_paint(const RouteResult& r, const tech::Technology& t) {
  std::vector<std::pair<tech::TileType, db::Rect>> out;
  for (const PaintRect& p : r.paint) {
    if (t.home_plane(p.type) == p.plane) {
      out.emplace_back(p.type, p.rect);
    }
  }
  return out;
}

}  // namespace hefesto::route::maze::test
