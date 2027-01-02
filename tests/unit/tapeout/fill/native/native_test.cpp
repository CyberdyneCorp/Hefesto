// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// generate_native() over a layout (tasks.md 8.1, 8.2): the bundled IHP and
// gf180mcu recipes on a synthetic technology whose current output style
// writes the PDK's drawn, filler, well and blockage GDS pairs. One internal
// unit is 10 nm.
//
// Owner: NATIVE.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mask/style/style.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/native/native.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"
#include "hefesto/tech/technology.hpp"

namespace fill = hefesto::tapeout::fill;
namespace db = hefesto::db;
namespace mask = hefesto::mask;
namespace tech = hefesto::tech;
using db::Rect;

namespace {

constexpr const char* kNative = "[cap:tapeout-fill-and-density][req:Native fill for KLayout-only PDKs]";
constexpr const char* kBlockage = "[cap:tapeout-fill-and-density][req:Fill blockage and protected regions]";
constexpr const char* kLimits = "[cap:tapeout-fill-and-density][req:Fill and density input limits]";

constexpr db::Coord kUm = 100;  // internal units per micrometre

/// A layer of the synthetic technology: a type on its own plane, written to
/// one GDS pair.
struct Layer {
  const char* type;
  int gds;
  int datatype;
};

struct Chip {
  hefesto::editor::EditorState ed;
  std::shared_ptr<const tech::Technology> tech;
  db::CellDef* top = nullptr;
  fill::RecipeCatalog catalog;
  fill::Recipe recipe;
  const fill::RuleSet* rules = nullptr;
  fill::RunControls controls;

  Chip(const std::string& pdk, const std::vector<Layer>& layers) {
    tech::TechnologyBuilder b;
    b.set_name("native");
    for (const Layer& l : layers) {
      REQUIRE(b.add_plane(std::string{"p_"} + l.type).ok());
    }
    mask::OutputStyle style;
    style.name = "gdsii";
    style.scale.scale_factor = 1;
    for (const Layer& l : layers) {
      const tech::TileType type = b.add_type(std::string{"p_"} + l.type, l.type).value();
      mask::LayerOp op;
      op.kind = mask::OpKind::op_or;
      op.types.set(type);
      mask::OutputLayer out;
      out.name = l.type;
      out.ops = {op};
      out.gds = mask::GdsLayer{l.gds, l.datatype};
      style.layers.push_back(std::move(out));
    }
    style.radius = style.compute_halo();
    tech = b.finalize().value();
    ed.technology = tech;
    auto shared = std::make_shared<const mask::OutputStyle>(std::move(style));
    ed.mask.output_styles.styles = {shared};
    ed.mask.output_styles.base = {shared};
    ed.mask.output_styles.current = 0;
    auto made = ed.cells.create("chip", tech->plane_count());
    REQUIRE(made.ok());
    top = made.value();
    top->flags().available = true;
    fill::CatalogSources sources;
    sources.pdk_variant = pdk;
    auto loaded = fill::load_catalog(sources, fill::Limits{});
    REQUIRE(loaded.ok());
    catalog = std::move(loaded).value();
    const fill::Recipe* found = fill::default_recipe(catalog, pdk);
    REQUIRE(found != nullptr);
    recipe = *found;
    rules = fill::find_rule_set(catalog, recipe.rule_set);
    REQUIRE(rules != nullptr);
  }

  void paint(const char* type, const Rect& um) {
    const Rect r{um.x0 * kUm, um.y0 * kUm, um.x1 * kUm, um.y1 * kUm};
    REQUIRE(db::paint_type(*top, *tech, r, *tech->find_type(type).id).ok());
    db::recompute_bbox(*top);
  }

  [[nodiscard]] fill::FillRequest request() const {
    fill::FillRequest out;
    out.session = &ed;
    out.top = top;
    out.recipe = &recipe;
    out.rules = rules;
    out.controls = controls;
    out.host.magic_compat = true;
    return out;
  }

  [[nodiscard]] fill::FillResult run() const {
    auto result = fill::generate(request());
    INFO((result.ok() ? std::string{} : result.error().text));
    REQUIRE(result.ok());
    return std::move(result).value();
  }

  [[nodiscard]] std::string error_code() const {
    const auto result = fill::generate(request());
    REQUIRE_FALSE(result.ok());
    return result.error().code;
  }
};

std::vector<Layer> ihp_layers() {
  return {{"chipedge", 189, 0}, {"m2", 10, 0},      {"m2fill", 10, 22},    {"m2block", 10, 23},
          {"m3", 30, 0},        {"m3fill", 30, 22}, {"nofill", 160, 0},    {"trans", 26, 0},
          {"activ", 1, 0},      {"difffill", 1, 22}, {"nwell", 31, 0}};
}

std::vector<Rect> on_layer(const fill::FillResult& r, std::string_view layer) {
  std::vector<Rect> out;
  for (const fill::FillShape& s : r.plan.shapes) {
    if (s.layer == layer) {
      out.push_back(s.rect);
    }
  }
  return out;
}

double area_in(const std::vector<Rect>& shapes, const Rect& w) {
  double sum = 0.0;
  for (const Rect& r : shapes) {
    const double x = static_cast<double>(std::min(r.x1, w.x1)) - std::max(r.x0, w.x0);
    const double y = static_cast<double>(std::min(r.y1, w.y1)) - std::max(r.y0, w.y0);
    sum += x > 0 && y > 0 ? x * y : 0.0;
  }
  return sum;
}

/// Whether a shape comes closer than `spacing` um to `um`.
bool any_near(const std::vector<Rect>& shapes, const Rect& um, double spacing) {
  const double s = spacing * kUm;
  return std::any_of(shapes.begin(), shapes.end(), [&](const Rect& r) {
    return r.x0 < um.x1 * kUm + s && r.x1 > um.x0 * kUm - s && r.y0 < um.y1 * kUm + s && r.y1 > um.y0 * kUm - s;
  });
}

std::size_t notes_with(const fill::FillResult& r, std::string_view code) {
  return static_cast<std::size_t>(
      std::count_if(r.notes.begin(), r.notes.end(), [&](const auto& d) { return d.code == code; }));
}

}  // namespace

TEST_CASE("IHP metal fill meets window minimum", kNative) {
  // Spec scenario: 1000 um x 1000 um, 5 % Metal2 drawn.
  Chip chip("ihp-sg13g2", ihp_layers());
  chip.paint("chipedge", Rect{0, 0, 1000, 1000});
  chip.paint("m2", Rect{0, 0, 50, 1000});
  const fill::FillResult r = chip.run();
  const std::vector<Rect> cells = on_layer(r, "Metal2");
  REQUIRE_FALSE(cells.empty());
  const Rect drawn{0, 0, 50 * kUm, 1000 * kUm};
  for (const db::Coord y : {0, 200}) {
    for (const db::Coord x : {0, 200}) {
      const Rect w{x * kUm, y * kUm, (x + 800) * kUm, (y + 800) * kUm};
      const double value = (area_in(cells, w) + area_in({drawn}, w)) / (800.0 * kUm * 800.0 * kUm);
      INFO(x << "," << y << " " << value);
      CHECK(value >= 0.25);
      CHECK(value <= 0.75);
    }
  }
  CHECK(r.shortfalls.empty());
  // Every shape is the recipe's 2 um square, 1 um from the drawn metal.
  CHECK(std::all_of(cells.begin(), cells.end(),
                    [](const Rect& c) { return c.width() == 2 * kUm && c.height() == 2 * kUm; }));
  CHECK_FALSE(any_near(cells, Rect{0, 0, 50, 1000}, 1.0));
  CHECK(r.plan.recipe_id == "ihp-native");
  CHECK(r.plan.shapes.front().type != r.plan.shapes.front().layer);
}

TEST_CASE("native fill is the same on every run and whatever the previous fill", kNative) {
  Chip chip("ihp-sg13g2", ihp_layers());
  chip.paint("chipedge", Rect{0, 0, 120, 90});
  chip.paint("m2", Rect{10, 10, 30, 50});
  const fill::FillResult first = chip.run();
  const fill::FillResult again = chip.run();
  REQUIRE(first.plan.shapes.size() == again.plan.shapes.size());
  CHECK(std::equal(first.plan.shapes.begin(), first.plan.shapes.end(), again.plan.shapes.begin(),
                   [](const auto& a, const auto& b) { return a.layer == b.layer && a.rect == b.rect; }));
}

TEST_CASE("a layer's nofill layer blocks that layer, NoFillerStack every layer", kBlockage) {
  Chip chip("ihp-sg13g2", ihp_layers());
  chip.paint("chipedge", Rect{0, 0, 200, 100});
  chip.paint("m2block", Rect{20, 20, 60, 60});
  chip.paint("nofill", Rect{120, 20, 160, 60});
  const fill::FillResult r = chip.run();
  const auto m2 = on_layer(r, "Metal2");
  const auto m3 = on_layer(r, "Metal3");
  CHECK_FALSE(any_near(m2, Rect{20, 20, 60, 60}, 0.0));
  CHECK(any_near(m3, Rect{20, 20, 60, 60}, 0.0));
  CHECK_FALSE(any_near(m2, Rect{120, 20, 160, 60}, 0.0));
  CHECK_FALSE(any_near(m3, Rect{120, 20, 160, 60}, 0.0));
  CHECK_FALSE(any_near(on_layer(r, "Activ"), Rect{120, 20, 160, 60}, 0.0));
}

TEST_CASE("keepouts: 1 um from TRANS, and from the edges of NWell but not inside it", kNative) {
  Chip chip("ihp-sg13g2", ihp_layers());
  chip.paint("chipedge", Rect{0, 0, 200, 100});
  chip.paint("trans", Rect{20, 20, 40, 40});
  chip.paint("nwell", Rect{100, 20, 160, 80});
  const fill::FillResult r = chip.run();
  CHECK_FALSE(any_near(on_layer(r, "Metal2"), Rect{20, 20, 40, 40}, 1.0));  // M2Fil.d
  const auto activ = on_layer(r, "Activ");
  CHECK_FALSE(any_near(activ, Rect{20, 20, 40, 40}, 1.0));  // AFil.e
  // AFil.d: 1 um on both sides of the well's boundary.
  for (const Rect& edge : {Rect{100, 20, 100, 80}, Rect{160, 20, 160, 80}, Rect{100, 20, 160, 20},
                           Rect{100, 80, 160, 80}}) {
    CHECK_FALSE(any_near(activ, edge, 1.0));
  }
  CHECK(any_near(activ, Rect{110, 30, 150, 70}, 0.0));     // filled inside the well
  CHECK(any_near(on_layer(r, "Metal2"), Rect{100, 20, 100, 80}, 1.0));  // no metal rule on it
}

TEST_CASE("a window blockages keep below its minimum is reported", kNative) {
  Chip chip("ihp-sg13g2", ihp_layers());
  chip.paint("chipedge", Rect{0, 0, 1000, 1000});
  chip.paint("m2block", Rect{0, 0, 800, 800});
  const fill::FillResult r = chip.run();
  REQUIRE_FALSE(r.shortfalls.empty());
  CHECK(r.shortfalls.front().layer == "Metal2");
  CHECK(r.shortfalls.front().window == Rect{0, 0, 800 * kUm, 800 * kUm});
  CHECK(r.shortfalls.front().value == 0.0);
  CHECK(r.shortfalls.front().minimum == Catch::Approx(0.25));  // M2Fil.h
  CHECK(notes_with(r, fill::codes::kWindowBelowMinimum) == r.shortfalls.size());
  CHECK(std::none_of(r.shortfalls.begin(), r.shortfalls.end(), [](const auto& s) { return s.layer == "Metal3"; }));
}

TEST_CASE("gf180mcu-native: dummy Poly2 only on dummy COMP, both clear of the circuit", kNative) {
  Chip chip("gf180mcuD", {{"edge", 0, 0},     {"ndiff", 22, 0},    {"filldiff", 22, 4}, {"poly", 30, 0},
                          {"fillpoly", 30, 4}, {"metal1", 34, 0},   {"fillm1", 34, 4},   {"fuse", 75, 0}});
  chip.paint("edge", Rect{0, 0, 200, 200});
  chip.paint("ndiff", Rect{40, 40, 60, 60});
  chip.paint("poly", Rect{130, 130, 135, 160});
  chip.paint("fuse", Rect{20, 120, 50, 150});
  const fill::FillResult r = chip.run();
  const auto comp = on_layer(r, "COMP");
  const auto poly = on_layer(r, "Poly2");
  REQUIRE_FALSE(comp.empty());
  REQUIRE_FALSE(poly.empty());
  for (const Rect& p : poly) {  // DPF.1: 0.3 um larger than its COMP square
    const Rect inner{p.x0 + 30, p.y0 + 30, p.x1 - 30, p.y1 - 30};
    CHECK(std::find(comp.begin(), comp.end(), inner) != comp.end());
  }
  CHECK_FALSE(any_near(comp, Rect{40, 40, 60, 60}, 3.5));      // DCF.4
  CHECK_FALSE(any_near(comp, Rect{130, 130, 135, 160}, 1.5));  // DCF.5
  CHECK_FALSE(any_near(poly, Rect{40, 40, 60, 60}, 3.2));      // DPF.4
  CHECK_FALSE(any_near(poly, Rect{130, 130, 135, 160}, 5.0));  // DPF.5
  CHECK_FALSE(any_near(on_layer(r, "Metal1"), Rect{20, 120, 50, 150}, 6.0));  // DM.8
  CHECK(on_layer(r, "Metal2").empty());  // the style does not write it
}

TEST_CASE("native fill stops on its limits and on Cancel", kLimits) {
  Chip chip("ihp-sg13g2", ihp_layers());
  chip.paint("chipedge", Rect{0, 0, 100, 100});
  SECTION("lattice sites") {
    chip.controls.limits.max_lattice_sites = 10;
    CHECK(chip.error_code() == fill::codes::kFillLimit);
  }
  SECTION("fill shapes") {
    chip.controls.limits.max_shapes = 10;
    CHECK(chip.error_code() == fill::codes::kFillLimit);
  }
  SECTION("windows") {
    chip.controls.limits.max_windows_per_rule = 1;
    chip.recipe.window = 50'000;
    chip.recipe.step = 50'000;
    CHECK(chip.error_code() == fill::codes::kFillLimit);
  }
  SECTION("cancel") {
    const std::atomic<bool> stop{true};
    chip.controls.cancel = &stop;
    CHECK(chip.error_code() == fill::codes::kFillCancelled);
  }
}

TEST_CASE("an output style that writes none of the recipe's layers is an error", kNative) {
  Chip chip("ihp-sg13g2", {{"chipedge", 189, 0}, {"m2", 10, 0}});  // no filler datatype
  chip.paint("chipedge", Rect{0, 0, 100, 100});
  CHECK(chip.error_code() == fill::codes::kNoRecipe);
}
