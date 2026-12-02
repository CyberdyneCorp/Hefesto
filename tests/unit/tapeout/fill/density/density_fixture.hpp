// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fixture of the density unit tests: a technology with one type per sky130
// density layer (diff, poly, li, m1..m5) and a background `nwell` on its own
// plane, an editor session over it, and a hand-built `density` output style
// (scale factor 1, so one internal unit stands for 1 µm and the scenarios'
// sizes are used as they are written).
//
// Owner: COVERAGE (openspec/changes/m13-tapeout-fill design D3).

#pragma once

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mask/style/style.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::tapeout::fill::test {

using db::Rect;

struct DensityFixture {
  editor::EditorState ed;
  std::shared_ptr<const tech::Technology> tech;
  compat::CompatSettings compat;
  tech::TileType nwell = 0;
  tech::TileType diff = 0;
  tech::TileType poly = 0;
  tech::TileType li = 0;
  std::array<tech::TileType, 5> metal{};

  explicit DensityFixture(bool magic_compat = true) {
    tech::TechnologyBuilder b;
    b.set_name("dens");
    REQUIRE(b.add_plane("well").ok());
    REQUIRE(b.add_plane("active").ok());
    REQUIRE(b.add_plane("local").ok());
    for (std::size_t i = 0; i < metal.size(); ++i) {
      REQUIRE(b.add_plane("metal" + std::to_string(i + 1)).ok());  // every plane before the types
    }
    nwell = b.add_type("well", "nwell").value();
    diff = b.add_type("active", "diff").value();
    poly = b.add_type("active", "poly").value();
    li = b.add_type("local", "li").value();
    for (std::size_t i = 0; i < metal.size(); ++i) {
      metal[i] = b.add_type("metal" + std::to_string(i + 1), "m" + std::to_string(i + 1)).value();
    }
    tech = b.finalize().value();
    ed.technology = tech;
    compat.magic_compat = magic_compat;
    ed.drc.compat = &compat;
    auto other = std::make_shared<const mask::OutputStyle>(style("gdsii"));
    auto density = std::make_shared<const mask::OutputStyle>(style("density"));
    ed.mask.output_styles.styles = {other, density};
    ed.mask.output_styles.base = {other, density};
    ed.mask.output_styles.current = 0;
  }

  [[nodiscard]] mask::OutputStyle style(std::string name) const {
    mask::OutputStyle s;
    s.name = std::move(name);
    s.scale.scale_factor = 1;
    add(s, "fom_all", diff);
    add(s, "poly_all", poly);
    add(s, "li_all", li);
    for (std::size_t i = 0; i < metal.size(); ++i) {
      add(s, "m" + std::to_string(i + 1) + "_all", metal[i]);
    }
    s.radius = s.compute_halo();
    return s;
  }

  static void add(mask::OutputStyle& s, std::string name, tech::TileType type) {
    mask::LayerOp op;
    op.kind = mask::OpKind::op_or;
    op.types.set(type);
    mask::OutputLayer l;
    l.name = std::move(name);
    l.ops = {op};
    s.layers.push_back(std::move(l));
  }

  /// Makes the `density` style current (as `cif ostyle density`).
  void select_density() { ed.mask.output_styles.current = 1; }

  db::CellDef& cell(const std::string& name) {
    auto made = ed.cells.create(name, tech->plane_count());
    REQUIRE(made.ok());
    made.value()->flags().available = true;
    return *made.value();
  }

  void paint(db::CellDef& def, tech::TileType type, const Rect& r,
             std::optional<db::TriangleSpec> triangle = std::nullopt) {
    REQUIRE(db::paint_type(def, *tech, r, type, triangle).ok());
    db::recompute_bbox(def);
  }

  /// `def` covered by nwell over `area`, so every tile cell spans its whole
  /// box and the reference denominator equals the tile.
  void background(db::CellDef& def, const Rect& area) { paint(def, nwell, area); }

  /// m1 over the left half of every `step` tile of `area`.
  void half_metal1(db::CellDef& def, const Rect& area, db::Coord step) {
    for (db::Coord y = area.y0; y < area.y1; y += step) {
      for (db::Coord x = area.x0; x < area.x1; x += step) {
        REQUIRE(db::paint_type(def, *tech, Rect{x, y, x + step / 2, y + step}, metal[0]).ok());
      }
    }
    db::recompute_bbox(def);
  }
};

}  // namespace hefesto::tapeout::fill::test
