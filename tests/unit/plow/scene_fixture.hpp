// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A plow scene for the engine unit tests (m12-plowing tasks.md 6, 7): the
// test technology with a `plowing` and a `drc` section, its DRC style
// compiled in one magic-compat mode, an edit cell painted with named
// types, the working planes loaded in the canonical frame of a plow to the
// right, and a rule context whose propagate callback records the queued
// edges.
// Owner: ENGINE.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string_view>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/plow/plane/working_planes.hpp"
#include "hefesto/plow/rules/rules.hpp"
#include "plow_fixture.hpp"

namespace hefesto::plow::test {

struct Paint {
  std::string_view type;
  db::Rect area;
};

class Scene {
 public:
  Scene(std::string_view plowing, std::string_view drc, std::initializer_list<Paint> paint, bool magic_compat = true)
      : compat_(magic_compat), t(plow_tech(plowing, drc, magic_compat)) {
    REQUIRE(t.ok());
    rules = compile(*t.tech, magic_compat);
    def = std::make_unique<db::CellDef>("plowed", t.tech->plane_count());
    db::Rect bbox;
    for (const Paint& p : paint) {
      paint_type(t.type(p.type), p.area);
      bbox = db::include(bbox, p.area);
    }
    def->set_bboxes(bbox, bbox);
    planes = std::make_unique<WorkingPlanes>(*def, t.tech->plane_count(), PlowDirection::east, db::Rect{}, halo());
    table = search_rule_table(*rules->plow_rules(), t.tech->plow_types());
  }

  [[nodiscard]] db::Coord halo() const { return rules->halo().value; }

  /// The rule context; queued edges land in `queued`.
  [[nodiscard]] RuleContext context() {
    return RuleContext{*planes, *rules->plow_rules(), t.tech->plow_types(), *t.tech, *rules, halo(), compat_,
                       Propagate{sink_}};
  }

  [[nodiscard]] Edge edge(std::string_view plane, db::Coord x, db::Coord ybot, db::Coord ytop, db::Coord newx,
                          std::string_view ltype, std::string_view rtype, std::uint8_t flags = 0) const {
    Edge e;
    e.plane = t.plane(plane);
    e.x = x;
    e.ybot = ybot;
    e.ytop = ytop;
    e.newx = newx;
    e.ltype = type_of(ltype);
    e.rtype = type_of(rtype);
    e.flags = flags;
    return e;
  }

  [[nodiscard]] tech::TileType type_of(std::string_view name) const {
    return name == "space" ? tech::kSpace : t.type(name);
  }

  /// Whether an edge at x over [ybot, ytop) with this newx was queued.
  [[nodiscard]] bool has(db::Coord x, db::Coord ybot, db::Coord ytop, db::Coord newx) const {
    return std::any_of(queued.begin(), queued.end(), [&](const Edge& e) {
      return e.x == x && e.ybot == ybot && e.ytop == ytop && e.newx == newx;
    });
  }
  [[nodiscard]] std::size_t count_at(db::Coord x) const {
    return static_cast<std::size_t>(
        std::count_if(queued.begin(), queued.end(), [&](const Edge& e) { return e.x == x; }));
  }

 private:
  void paint_type(tech::TileType type, const db::Rect& area) {
    db::PaintRow row{};
    row.fill(type);
    for (std::size_t p = tech::kFirstUserPlane; p < t.tech->plane_count(); ++p) {
      const auto plane = static_cast<tech::PlaneId>(p);
      if ((t.tech->type_planes(type) & tech::plane_bit(plane)) != 0) {
        REQUIRE(def->plane(plane).paint(area, row).ok());
      }
    }
  }

  bool compat_;
  std::function<void(const Edge&)> sink_ = [this](const Edge& e) { queued.push_back(e); };

 public:
  Loaded t;
  std::shared_ptr<const drc::RuleSet> rules;
  std::unique_ptr<db::CellDef> def;
  std::unique_ptr<WorkingPlanes> planes;
  std::vector<RuleEntry> table;
  std::vector<Edge> queued;
};

}  // namespace hefesto::plow::test
