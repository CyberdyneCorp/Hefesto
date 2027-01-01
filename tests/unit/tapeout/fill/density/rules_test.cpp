// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The pure parts of the native density rules (tasks.md 6.3-6.5): layer
// expressions, window placement with the IHP backup windows, the prefix-sum
// area grid, boundary selection and the global arithmetic.
//
// Owner: RULES.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/mask/style/style.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/density/rules.hpp"

namespace fill = hefesto::tapeout::fill;
namespace db = hefesto::db;

namespace {

constexpr const char* kRules = "[cap:tapeout-fill-and-density][req:Density rule sets]";
constexpr const char* kBoundary = "[cap:tapeout-fill-and-density][req:Density boundary selection]";

fill::RuleSet boundary_set(std::vector<fill::BoundaryLayer> layers, std::vector<std::string> pdks) {
  fill::RuleSet set;
  set.id = "test";
  set.pdks = std::move(pdks);
  set.boundary = std::move(layers);
  return set;
}

}  // namespace

TEST_CASE("IHP edge window", kRules) {
  // Spec scenario: a 1000 um chip, 800/400 um windows: x = 0, then a backup
  // column ending at 1000 because 800 + 0*400 < 1000.
  CHECK(fill::axis_origins(0, 1000, 800, 400, true) == std::vector<db::Coord>{0, 200});
  const auto origins = fill::window_origins(db::Rect{0, 0, 1000, 1000}, 800, 400);
  REQUIRE(origins.size() == 4);
  CHECK(origins[0] == db::Point{0, 0});
  CHECK(origins[1] == db::Point{200, 0});  // x inner
  CHECK(origins[2] == db::Point{0, 200});
  CHECK(origins[3] == db::Point{200, 200});
}

TEST_CASE("window placement: whole steps, backup edges and narrow regions", kRules) {
  // 1700 x 900 (TAPEOUT-FILL-DEN-07): x 0, 400, 800 and the backup 900.
  CHECK(fill::axis_origins(0, 1700, 800, 400, true) == std::vector<db::Coord>{0, 400, 800, 900});
  CHECK(fill::axis_origins(0, 900, 800, 400, true) == std::vector<db::Coord>{0, 100});
  // Covered by whole steps: no backup.
  CHECK(fill::axis_origins(0, 1200, 800, 400, true) == std::vector<db::Coord>{0, 400});
  // Without backup edges the last partial step is not measured.
  CHECK(fill::axis_origins(0, 1000, 800, 400, false) == std::vector<db::Coord>{0});
  // Narrower than one window: the one window at the origin (clipped by the caller).
  CHECK(fill::axis_origins(-50, 300, 800, 400, true) == std::vector<db::Coord>{-50});
  CHECK(fill::axis_origins(0, 0, 800, 400, true).empty());
  CHECK(fill::axis_origins(0, 100, 0, 400, true).empty());
}

TEST_CASE("layer expressions parse into terms", "[cap:tapeout-fill-and-density][req:Fill recipe and rule-set data]") {
  const auto terms = fill::parse_layer_expression("8/0 + 8/22 - 8/24");
  REQUIRE(terms.ok());
  REQUIRE(terms.value().size() == 3);
  CHECK(terms.value()[0].matches(8, 0));
  CHECK_FALSE(terms.value()[0].matches(8, 22));
  CHECK_FALSE(terms.value()[1].subtract);
  CHECK(terms.value()[2].subtract);
  CHECK(terms.value()[2].matches(8, 24));

  const auto ranges = fill::parse_layer_expression("67/0-4,6-9,45-* + 56/28");
  REQUIRE(ranges.ok());
  const fill::LayerTerm& li = ranges.value()[0];
  CHECK(li.matches(67, 4));
  CHECK_FALSE(li.matches(67, 5));
  CHECK(li.matches(67, 7));
  CHECK_FALSE(li.matches(67, 44));
  CHECK(li.matches(67, 1000));
  CHECK_FALSE(li.matches(68, 0));

  const auto name = fill::parse_layer_expression("m1_all");
  REQUIRE(name.ok());
  CHECK(name.value()[0].name == "m1_all");
  CHECK_FALSE(name.value()[0].matches(68, 20));

  const auto bad = fill::parse_layer_expression("8/0 ++ 8/22");
  REQUIRE_FALSE(bad.ok());
  CHECK(bad.error().code == fill::codes::kInvalidRuleFile);
}

TEST_CASE("terms resolve against the output style's GDS numbers and names", kRules) {
  hefesto::mask::OutputStyle style;
  for (const auto& [name, layer, datatype, temp] :
       std::vector<std::tuple<std::string, int, int, bool>>{{"MET1", 68, 20, false}, {"M1FILL", 36, 28, false},
                                                            {"tmp", 68, 20, true}, {"MET2", 69, 20, false}}) {
    hefesto::mask::OutputLayer l;
    l.name = name;
    l.temporary = temp;
    l.gds = hefesto::mask::GdsLayer{layer, datatype};
    style.layers.push_back(l);
  }
  const auto terms = fill::parse_layer_expression("68/0-4,6-9,11-43,45-* + 36/28 + MET2 + 99/0");
  REQUIRE(terms.ok());
  const auto resolved = fill::resolve_terms(terms.value(), style);
  CHECK(resolved[0] == std::vector<std::size_t>{0});  // the templayer is never written
  CHECK(resolved[1] == std::vector<std::size_t>{1});
  CHECK(resolved[2] == std::vector<std::size_t>{3});
  CHECK(resolved[3].empty());  // absent from this variant: measures zero
}

TEST_CASE("the area grid measures windows from prefix sums", kRules) {
  fill::AreaGrid grid({0, 400, 800, 1000, 200}, {0, 200, 800, 1000});
  grid.add(db::Rect{0, 0, 500, 500});
  grid.add(db::Rect{900, 900, 1100, 1100});  // clipped to the grid
  grid.add_triangle(db::Rect{0, 900, 100, 1000}, db::Diagonal::nw_se, false);  // a split tile: half
  grid.finish();
  CHECK(grid.area(db::Rect{0, 0, 800, 800}) == 250'000.0);
  CHECK(grid.area(db::Rect{200, 200, 1000, 1000}) == 300.0 * 300.0 + 100.0 * 100.0);
  CHECK(grid.area(db::Rect{0, 0, 1000, 1000}) == 250'000.0 + 10'000.0 + 5'000.0);
  CHECK(grid.area(db::Rect{0, 0, 801, 800}) == 0.0);  // not on grid lines
}

TEST_CASE("a split tile crossing window edges counts its triangle in each window", kRules) {
  // Q-TAPEOUT-236: the triangle (100,100) (100,300) (300,100), below the
  // `\` diagonal of the 200 x 200 tile, over windows 200 units wide.
  const std::vector<db::Coord> lines{0, 200, 400};
  fill::AreaGrid below(lines, lines);
  below.add_triangle(db::Rect{100, 100, 300, 300}, db::Diagonal::nw_se, false);
  below.finish();
  CHECK(below.area(db::Rect{0, 0, 200, 200}) == 10'000.0);  // the whole corner square
  CHECK(below.area(db::Rect{200, 0, 400, 200}) == 5'000.0);
  CHECK(below.area(db::Rect{0, 200, 200, 400}) == 5'000.0);
  CHECK(below.area(db::Rect{200, 200, 400, 400}) == 0.0);  // none of the triangle
  CHECK(below.area(db::Rect{0, 0, 400, 400}) == 20'000.0);
  // The other side of `\`, and the right (lower) side of `/`, as plane tiles.
  fill::AreaGrid above(lines, lines);
  db::TileView tile;
  tile.area = db::Rect{100, 100, 300, 300};
  tile.split = true;
  tile.diagonal = db::Diagonal::nw_se;
  tile.right_side = true;
  above.add(tile);
  above.finish();
  CHECK(above.area(db::Rect{200, 200, 400, 400}) == 10'000.0);
  CHECK(above.area(db::Rect{0, 0, 200, 200}) == 0.0);
  fill::AreaGrid slash(lines, lines);
  slash.add_triangle(db::Rect{100, 100, 300, 300}, db::Diagonal::ne_sw, true);
  slash.finish();
  CHECK(slash.area(db::Rect{200, 0, 400, 200}) == 10'000.0);
  CHECK(slash.area(db::Rect{0, 200, 200, 400}) == 0.0);
  CHECK(slash.area(db::Rect{0, 0, 200, 200}) == 5'000.0);
}

TEST_CASE("sky130 met2 over-density", kRules) {
  // Spec scenario: 1 mm^2 boundary, merged met2 + met2fill 0.62 mm^2.
  fill::DensityRule m2;
  m2.id = "m2.pd.1d";
  m2.max = 0.60;
  const fill::GlobalValue g = fill::global_value(m2, 0.62, 0.62, 1.0);
  CHECK(g.value == Catch::Approx(0.62));
  CHECK_FALSE(g.pass);
  CHECK_FALSE(g.unmerged.has_value());
}

TEST_CASE("Unmerged sum informational", kRules) {
  // Spec scenario (Q-TAPEOUT-10, -76): merged 0.55 passes; the unmerged 0.65
  // is reported and would change the verdict (TAPEOUT-DENSITY-006).
  fill::DensityRule m2;
  m2.max = 0.60;
  const fill::GlobalValue g = fill::global_value(m2, 0.55, 0.65, 1.0);
  CHECK(g.pass);
  REQUIRE(g.unmerged.has_value());
  CHECK(*g.unmerged == Catch::Approx(0.65));
  CHECK(g.unmerged_changes_verdict);
  // Bounds are inclusive.
  CHECK(fill::within_bounds(m2, 0.60));
  CHECK(fill::global_value(m2, 0.0, 0.0, 0.0).value == 0.0);
}

TEST_CASE("Value at an exclusive bound", kRules) {
  // Q-TAPEOUT-341: the bound itself fails only for a rule that says so.
  fill::DensityRule rule;
  rule.min = 0.25;
  rule.max = 0.75;
  CHECK(fill::within_bounds(rule, 0.25));
  CHECK(fill::within_bounds(rule, 0.75));
  rule.exclusive = true;
  CHECK_FALSE(fill::within_bounds(rule, 0.25));
  CHECK_FALSE(fill::within_bounds(rule, 0.75));
  CHECK(fill::within_bounds(rule, 0.7499));
  CHECK(fill::within_bounds(rule, 0.2501));
  CHECK_FALSE(fill::within_bounds(rule, 0.7501));
  CHECK_FALSE(fill::global_value(rule, 0.75, 0.75, 1.0).pass);
}

TEST_CASE("No boundary layer", kBoundary) {
  // Spec scenario: neither 235/4 nor FIXED_BBOX: the bounding box, stated.
  db::CellDef top("chip", 1);
  top.set_bboxes(db::Rect{0, 0, 900, 700}, db::Rect{0, 0, 900, 700});
  const auto set = boundary_set({{"prBoundary", {235, 4}}}, {"sky130A"});
  const fill::Boundary b = fill::select_boundary(top, set, [](const fill::BoundaryLayer&) { return std::nullopt; });
  CHECK(b.source == "bbox");
  CHECK(b.box == db::Rect{0, 0, 900, 700});
  REQUIRE(b.notes.size() == 1);
  CHECK(b.notes[0].code == fill::codes::kBoundaryFallback);

  db::set_property(top, "FIXED_BBOX", db::DimensionList{{-10, -10, 1000, 1000}});
  const fill::Boundary fixed = fill::select_boundary(top, set, nullptr);
  CHECK(fixed.source == "FIXED_BBOX");
  CHECK(fixed.box == db::Rect{-10, -10, 1000, 1000});
}

TEST_CASE("gf180mcu Caravel boundary", kBoundary) {
  // Spec scenario (Q-TAPEOUT-122): no PR_bndry shape, a 235/4 boundary.
  db::CellDef top("chip", 1);
  const auto set = boundary_set({{"PR_bndry", {0, 0}}, {"prBoundary (Caravel precheck)", {235, 4}}}, {"gf180mcuD"});
  const fill::Boundary b = fill::select_boundary(top, set, [](const fill::BoundaryLayer& l) {
    return l.gds == fill::GdsPair{235, 4} ? std::optional{db::Rect{0, 0, 500, 500}} : std::nullopt;
  });
  CHECK(b.source == "prBoundary (Caravel precheck)");
  CHECK(b.box == db::Rect{0, 0, 500, 500});
  CHECK(b.notes.empty());
}

TEST_CASE("IHP prBoundary and EdgeSeal that differ warn and use prBoundary", kBoundary) {
  db::CellDef top("chip", 1);
  const auto set = boundary_set({{"prBoundary", {189, 0}}, {"EdgeSeal.boundary", {39, 4}}}, {"ihp-sg13g2"});
  const auto boxes = [](const fill::BoundaryLayer& l) {
    return std::optional{l.gds == fill::GdsPair{189, 0} ? db::Rect{0, 0, 1000, 1000} : db::Rect{5, 5, 995, 995}};
  };
  const fill::Boundary b = fill::select_boundary(top, set, boxes);
  CHECK(b.source == "prBoundary");
  REQUIRE(b.notes.size() == 1);
  CHECK(b.notes[0].code == fill::codes::kIhpBoundaryMismatch);
  CHECK(b.notes[0].text.find("prBoundary and EdgeSeal differ") != std::string::npos);
  // Not an IHP rule set: no warning.
  const fill::Boundary other = fill::select_boundary(top, boundary_set(set.boundary, {"gf180mcuD"}), boxes);
  CHECK(other.notes.empty());
}
