// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sky130 stepped density check (capability tapeout-fill-and-density,
// "sky130 stepped density check"; openspec/changes/m13-tapeout-fill tasks
// 6.2): the spec scenarios, the true-window values and their flag
// (Q-TAPEOUT-5), POLY informational (Q-TAPEOUT-16), the Q-MASK-325 branch on
// the density path, the window cap and thread-count independence. The
// fixture uses 1 internal unit = 1 µm with a 70-unit step.
//
// Owner: COVERAGE.

#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

#include "density_fixture.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/tapeout/fill/density/stepped.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"
#include "hefesto/tapeout/fill/recipe/limits.hpp"

namespace hefesto::tapeout::fill::test {

namespace {

constexpr std::int64_t kStep = 70;
constexpr std::size_t kFom = 0;
constexpr std::size_t kPoly = 1;
constexpr std::size_t kMet1 = 3;

std::string format3(double v) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.3f", v);
  return buf;
}

SteppedRequest request(const DensityFixture& f, const db::CellDef& top, bool magic_compat = true) {
  SteppedRequest r;
  r.session = &f.ed;
  r.top = &top;
  r.step = kStep;
  r.magic_compat = magic_compat;
  return r;
}

// Synthetic tiles: every reference value `value` for `layer`, full tiles.
std::vector<SteppedTile> uniform_tiles(const SteppedShape& s, std::size_t layer, double value) {
  std::vector<SteppedTile> tiles(static_cast<std::size_t>(s.tile_count()));
  for (SteppedTile& t : tiles) {
    t.reference[layer] = value;
    t.area = s.step_x * s.step_y;
  }
  return tiles;
}

}  // namespace

TEST_CASE("Exactly 700 µm square", "[cap:tapeout-fill-and-density][req:sky130 stepped density check]") {
  DensityFixture f;
  db::CellDef& top = f.cell("chip");
  f.background(top, Rect{0, 0, 700, 700});
  f.half_metal1(top, Rect{0, 0, 700, 700}, 70);
  const diag::Outcome<SteppedResult> r = stepped_check(request(f, top));
  REQUIRE(r.ok());
  const SteppedResult& res = r.value();
  CHECK(res.shape.window_count() == 1);
  CHECK(format3(res.shape.xfrac) == "1.000");
  const SteppedLayerResult& met1 = res.layers[kMet1];
  REQUIRE(met1.windows.size() == 1);
  CHECK(met1.windows[0].x == 0);
  CHECK(met1.windows[0].y == 0);
  CHECK(format3(met1.windows[0].reference) == "0.500");
  CHECK(met1.windows[0].check == BoundCheck::pass);
  CHECK(met1.windows[0].area == Rect{0, 0, 700, 700});
  CHECK(met1.global.check == BoundCheck::pass);
  CHECK(met1.pass);
  CHECK_FALSE(met1.windows[0].differs);
  CHECK_FALSE(res.fixed_bbox);
}

TEST_CASE("Fractional last column", "[cap:tapeout-fill-and-density][req:sky130 stepped density check]") {
  const SteppedShape s = stepped_shape(Rect{0, 0, 735, 700}, kStep, kStep);
  CHECK(s.xtiles == 11);
  CHECK(s.ytiles == 10);
  CHECK(s.xfrac == 0.5);
  CHECK(s.yfrac == 1.0);
  REQUIRE(check_stepped_shape(s).ok());
  // Only the last column is covered: window (1, 0) adds 9 x 0.5 + 0.5 = 5
  // over A = 81 + 9 * 0.5 + 9 + 0.5 = 95; the chip adds the same 5 over
  // A_g = 10 * 9 + 9 * 0.5 + 10 + 0.5 = 105.
  std::vector<SteppedTile> tiles = uniform_tiles(s, kMet1, 0.0);
  for (std::int64_t y = 0; y < s.ytiles; ++y) {
    tiles[static_cast<std::size_t>(y * s.xtiles + 10)].reference[kMet1] = 1.0;
  }
  const SteppedResult r = aggregate_stepped(s, tiles);
  const auto& windows = r.layers[kMet1].windows;
  REQUIRE(windows.size() == 2);
  CHECK(windows[0].reference == 0.0);
  CHECK(windows[1].reference == 5.0 / 95.0);
  CHECK(windows[1].area == Rect{70, 0, 735, 700});
  CHECK(r.layers[kMet1].global.reference == 5.0 / 105.0);
}

TEST_CASE("Too small", "[cap:tapeout-fill-and-density][req:sky130 stepped density check]") {
  const SteppedShape s = stepped_shape(Rect{0, 0, 500, 900}, kStep, kStep);
  const diag::Status st = check_stepped_shape(s);
  REQUIRE_FALSE(st.ok());
  CHECK(st.error().code == "TAPEOUT-DENSITY-001");
  CHECK(st.error().text == "Layout is < 700um x 700um;  cannot run density checks.");

  // Q-TAPEOUT-247: with magic-compat ON the tiles are measured first, as
  // check_density.py prints them before its too-small line; OFF stops
  // before measuring.
  for (const bool on : {true, false}) {
    INFO("magic-compat " << on);
    DensityFixture f(on);
    db::CellDef& top = f.cell("chip");
    f.background(top, Rect{0, 0, 500, 900});
    f.half_metal1(top, Rect{0, 0, 500, 900}, 70);
    const diag::Outcome<SteppedResult> r = stepped_check(request(f, top, on));
    if (!on) {
      REQUIRE_FALSE(r.ok());
      CHECK(r.error().code == "TAPEOUT-DENSITY-001");
      continue;
    }
    REQUIRE(r.ok());
    CHECK(r.value().too_small);
    CHECK_FALSE(r.value().pass);
    CHECK(r.value().shape.xtiles == 8);
    CHECK(r.value().shape.ytiles == 13);
    REQUIRE(r.value().tiles.size() == 8 * 13);
    CHECK(format3(r.value().tiles[0].reference[kMet1]) == "0.500");
    CHECK(r.value().layers[kMet1].windows.empty());  // nothing aggregated
  }
}

// Q-TAPEOUT-124 (b): check_density.py prints "Failed to read XTILES or YTILES
// from output." for a zero-tile extent; Hefesto reports the too-small failure
// in both magic-compat modes.
TEST_CASE("Zero-height extent", "[cap:tapeout-fill-and-density][req:sky130 stepped density check]") {
  const SteppedShape s = stepped_shape(Rect{0, 0, 800, 0}, kStep, kStep);
  CHECK(s.ytiles == 0);
  const diag::Status st = check_stepped_shape(s);
  REQUIRE_FALSE(st.ok());
  CHECK(st.error().code == "TAPEOUT-DENSITY-001");
  CHECK(st.error().text.find("XTILES") == std::string::npos);

  for (const bool on : {true, false}) {
    DensityFixture f(on);
    db::CellDef& top = f.cell("chip");
    f.background(top, Rect{0, 0, 800, 800});
    db::set_property(top, "FIXED_BBOX", db::DimensionList{{0, 0, 800, 0}});
    const diag::Outcome<SteppedResult> r = stepped_check(request(f, top, on));
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == "TAPEOUT-DENSITY-001");
  }
}

TEST_CASE("The extent comes from FIXED_BBOX when set", "[cap:tapeout-fill-and-density][req:sky130 stepped density check]") {
  DensityFixture f;
  db::CellDef& top = f.cell("chip");
  f.background(top, Rect{0, 0, 700, 700});
  db::set_property(top, "FIXED_BBOX", db::DimensionList{{0, 0, 735, 700}});
  const diag::Outcome<SteppedResult> r = stepped_check(request(f, top));
  REQUIRE(r.ok());
  CHECK(r.value().fixed_bbox);
  CHECK(r.value().shape.xtiles == 11);
  CHECK(r.value().shape.extent == Rect{0, 0, 735, 700});
}

TEST_CASE("Reference and true-window values diverge on sparse tiles",
          "[cap:tapeout-fill-and-density][req:Density report]") {
  DensityFixture f;
  db::CellDef& top = f.cell("chip");
  // No background: each tile cell's bounding box is its 35 x 70 metal, so
  // the reference reads 1.0 where the true density is 0.5 (Q-TAPEOUT-5).
  // FIXED_BBOX keeps the extent at 700 x 700 (the paint ends at x = 665).
  f.half_metal1(top, Rect{0, 0, 700, 700}, 70);
  db::set_property(top, "FIXED_BBOX", db::DimensionList{{0, 0, 700, 700}});
  const diag::Outcome<SteppedResult> r = stepped_check(request(f, top));
  REQUIRE(r.ok());
  const SteppedLayerResult& met1 = r.value().layers[kMet1];
  REQUIRE(met1.windows.size() == 1);
  CHECK(met1.windows[0].reference == 1.0);
  CHECK(met1.windows[0].true_value == 0.5);
  CHECK(met1.windows[0].differs);
  CHECK(met1.global.differs);
  // The verdict follows the reference values.
  CHECK(met1.windows[0].check == BoundCheck::above);
  CHECK_FALSE(met1.pass);
  CHECK_FALSE(r.value().pass);
}

TEST_CASE("Paint past FIXED_BBOX counts in the reference but not in the true value",
          "[cap:tapeout-fill-and-density][req:Density report]") {
  // Regression: the last column's true numerator was measured over the
  // whole tile cell, so m1 at x = 735..770 (outside the 735 µm extent)
  // raised the true values (Q-TAPEOUT-75 (b)).
  DensityFixture f;
  db::CellDef& top = f.cell("chip");
  f.background(top, Rect{0, 0, 770, 700});
  f.paint(top, f.metal[0], Rect{735, 0, 770, 700});
  db::set_property(top, "FIXED_BBOX", db::DimensionList{{0, 0, 735, 700}});
  const diag::Outcome<SteppedResult> r = stepped_check(request(f, top));
  REQUIRE(r.ok());
  const SteppedLayerResult& met1 = r.value().layers[kMet1];
  REQUIRE(met1.windows.size() == 2);
  // The script measures each last-column tile cell (700..770) whole: 0.5.
  CHECK(met1.windows[1].reference == 2.5 / 95.0);
  CHECK(met1.windows[1].true_value == 0.0);
  CHECK(met1.windows[1].differs);
  CHECK(met1.global.true_value == 0.0);
}

TEST_CASE("The true-window flag starts at a difference of 0.001",
          "[cap:tapeout-fill-and-density][req:Density report]") {
  const SteppedShape s = stepped_shape(Rect{0, 0, 700, 700}, kStep, kStep);
  std::vector<SteppedTile> tiles = uniform_tiles(s, kMet1, 0.5);
  for (SteppedTile& t : tiles) {
    t.covered[kMet1] = t.area / 2;
  }
  CHECK_FALSE(aggregate_stepped(s, tiles).layers[kMet1].windows[0].differs);
  for (SteppedTile& t : tiles) {
    t.reference[kMet1] = 0.5 + 0.002;
  }
  CHECK(aggregate_stepped(s, tiles).layers[kMet1].windows[0].differs);
}

TEST_CASE("POLY is measured but never bounded", "[cap:tapeout-fill-and-density][req:sky130 stepped density check]") {
  const SteppedLayer& poly = stepped_layers()[kPoly];
  CHECK(poly.name == "POLY");
  CHECK(poly.informational());
  CHECK(check_bounds(poly, 0.0) == BoundCheck::unbounded);
  CHECK(check_bounds(poly, 1.0) == BoundCheck::unbounded);
  CHECK(stepped_error_line(poly, BoundCheck::unbounded).empty());

  DensityFixture f;
  db::CellDef& top = f.cell("chip");
  f.background(top, Rect{0, 0, 700, 700});
  f.paint(top, f.poly, Rect{0, 0, 700, 700});
  const diag::Outcome<SteppedResult> r = stepped_check(request(f, top));
  REQUIRE(r.ok());
  const SteppedLayerResult& p = r.value().layers[kPoly];
  CHECK(p.windows[0].reference == 1.0);
  CHECK(p.windows[0].check == BoundCheck::unbounded);
  CHECK(p.pass);
  // FOM is empty, so the run fails on FOM alone.
  CHECK(r.value().layers[kFom].windows[0].check == BoundCheck::below);
  CHECK_FALSE(r.value().pass);
}

TEST_CASE("Error lines and limits follow check_density.py",
          "[cap:tapeout-fill-and-density][req:sky130 stepped density check]") {
  const auto& layers = stepped_layers();
  CHECK(stepped_error_line(layers[kFom], BoundCheck::below) == "***Error:  FOM Density < 33%");
  CHECK(stepped_error_line(layers[kFom], BoundCheck::above) == "***Error:  FOM Density > 57%");
  CHECK(stepped_error_line(layers[2], BoundCheck::below) == "***Error:  LI Density < 35%");
  CHECK(stepped_error_line(layers[kMet1], BoundCheck::above) == "***Error:  MET1 Density > 60%");
  CHECK(stepped_error_line(layers[7], BoundCheck::below) == "***Error:  MET5 Density < 45%");
  CHECK(stepped_error_line(layers[7], BoundCheck::above) == "***Error:  MET5 Density > 76%");
  CHECK(stepped_error_line(layers[kMet1], BoundCheck::pass).empty());
  // Strict comparisons: the bound itself passes.
  CHECK(check_bounds(layers[kMet1], 0.35) == BoundCheck::pass);
  CHECK(check_bounds(layers[kMet1], 0.60) == BoundCheck::pass);
  CHECK(check_bounds(layers[kMet1], 0.3499) == BoundCheck::below);
}

TEST_CASE("Sums follow CPython's compensated float sum", "[cap:tapeout-fill-and-density][req:sky130 stepped density check]") {
  const std::vector<double> tenths(10, 0.1);
  CHECK(python_sum(tenths) == 1.0);  // a plain left-to-right sum gives 0.9999999999999999
  const std::vector<double> cancel{1e16, 1.0, -1e16};
  CHECK(python_sum(cancel) == 1.0);
  CHECK(python_sum(std::span<const double>{}) == 0.0);
}

TEST_CASE("Split tiles on the density path follow Q-MASK-325 in each mode",
          "[cap:tapeout-fill-and-density][req:Window coverage measurement]") {
  for (const bool on : {true, false}) {
    DensityFixture f(on);
    db::CellDef& top = f.cell("chip");
    f.background(top, Rect{0, 0, 700, 700});
    f.paint(top, f.metal[0], Rect{0, 0, 70, 70}, db::TriangleSpec{db::Diagonal::ne_sw, true});
    const diag::Outcome<SteppedResult> r = stepped_check(request(f, top, on));
    REQUIRE(r.ok());
    const SteppedWindow& w = r.value().layers[kMet1].windows[0];
    // ON: the triangle counts as its 70 x 70 rectangle; OFF: as half of it.
    CHECK(w.reference == (on ? 1.0 / 100.0 : 0.5 / 100.0));
    CHECK(w.true_value == (on ? 4900.0 / 490000.0 : 2450.0 / 490000.0));
  }
}

TEST_CASE("Too many density tiles stop before anything is measured",
          "[cap:tapeout-fill-and-density][req:Fill and density input limits]") {
  const SteppedShape s = stepped_shape(Rect{0, 0, 2100, 2100}, 1, 1);
  const diag::Status st = check_stepped_shape(s);
  REQUIRE_FALSE(st.ok());
  CHECK(st.error().code == "TAPEOUT-DENSITY-007");
  // Factors that overflow 64 bits when multiplied are refused too.
  SteppedShape huge = s;
  huge.xtiles = std::int64_t{1} << 40;
  huge.ytiles = std::int64_t{1} << 40;
  CHECK(check_stepped_shape(huge).error().code == "TAPEOUT-DENSITY-007");

  DensityFixture f;
  db::CellDef& top = f.cell("chip");
  f.background(top, Rect{0, 0, 2100, 2100});
  SteppedRequest req = request(f, top);
  req.step = 1;
  std::size_t measured = 0;
  req.controls.progress = [&measured](std::size_t, std::size_t) { ++measured; };
  const diag::Outcome<SteppedResult> r = stepped_check(req);
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == "TAPEOUT-DENSITY-007");
  CHECK(measured == 0);
}

TEST_CASE("The density tile cap follows the run's limits",
          "[cap:tapeout-fill-and-density][req:Fill and density input limits]") {
  const SteppedShape s = stepped_shape(Rect{0, 0, 770, 770}, kStep, kStep);  // 11 x 11 tiles
  CHECK(check_stepped_shape(s, 121).ok());
  CHECK(check_stepped_shape(s, 120).error().code == "TAPEOUT-DENSITY-007");

  DensityFixture f;
  db::CellDef& top = f.cell("chip");
  f.background(top, Rect{0, 0, 770, 770});
  SteppedRequest req = request(f, top);
  req.controls.limits.max_windows_per_rule = 120;
  const diag::Outcome<SteppedResult> low = stepped_check(req);
  REQUIRE_FALSE(low.ok());
  CHECK(low.error().code == "TAPEOUT-DENSITY-007");
  req.controls.limits.max_windows_per_rule = 121;
  CHECK(stepped_check(req).ok());
}

TEST_CASE("Cancelling during the window pass produces nothing",
          "[cap:tapeout-fill-and-density][req:In-process execution on every platform]") {
  // Regression: cancel was checked only per tile, so the window and chip
  // pass after the last tile could not be stopped.
  DensityFixture f;
  db::CellDef& top = f.cell("chip");
  f.background(top, Rect{0, 0, 770, 840});  // 11 x 12 tiles, 3 window rows per layer
  const SteppedShape shape = stepped_shape(Rect{0, 0, 770, 840}, kStep, kStep);
  const auto tiles = static_cast<std::uint64_t>(shape.tile_count());
  CHECK(stepped_progress_total(shape) == tiles + kSteppedLayerCount * 3);
  for (const std::uint64_t at : {tiles, tiles + 4}) {
    std::atomic<bool> cancel{false};
    std::uint64_t last = 0;
    SteppedRequest req = request(f, top);
    req.controls.threads = 1;
    req.controls.cancel = &cancel;
    req.controls.progress = [&](std::uint64_t done, std::uint64_t total) {
      CHECK(total == stepped_progress_total(shape));
      last = done;
      if (done == at) {
        cancel.store(true);
      }
    };
    const diag::Outcome<SteppedResult> r = stepped_check(req);
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == "TAPEOUT-DENSITY-009");
    CHECK(last == at);
  }
}

TEST_CASE("A cancelled density check produces nothing", "[cap:tapeout-fill-and-density][req:In-process execution on every platform]") {
  DensityFixture f;
  db::CellDef& top = f.cell("chip");
  f.background(top, Rect{0, 0, 700, 700});
  const std::atomic<bool> cancel{true};
  SteppedRequest req = request(f, top);
  req.controls.cancel = &cancel;
  const diag::Outcome<SteppedResult> r = stepped_check(req);
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == "TAPEOUT-DENSITY-009");
}

TEST_CASE("The stepped check is independent of the thread count",
          "[cap:tapeout-fill-and-density][req:In-process execution on every platform]") {
  DensityFixture f;
  db::CellDef& top = f.cell("chip");
  f.background(top, Rect{0, 0, 790, 845});
  for (db::Coord i = 0; i < 30; ++i) {
    const db::Coord x = (i * 97) % 760;
    const db::Coord y = (i * 61) % 820;
    f.paint(top, f.metal[static_cast<std::size_t>(i) % 5], Rect{x, y, x + 13 + i, y + 29});
    f.paint(top, f.diff, Rect{y % 760, x % 820, y % 760 + 40, x % 820 + 7});
  }
  SteppedRequest one = request(f, top);
  one.controls.threads = 1;
  SteppedRequest many = request(f, top);
  many.controls.threads = 5;
  std::size_t calls = 0;
  many.controls.progress = [&calls](std::size_t done, std::size_t total) {
    ++calls;
    CHECK(done <= total);
  };
  const diag::Outcome<SteppedResult> a = stepped_check(one);
  const diag::Outcome<SteppedResult> b = stepped_check(many);
  REQUIRE(a.ok());
  REQUIRE(b.ok());
  CHECK(calls == stepped_progress_total(b.value().shape));
  for (std::size_t l = 0; l < kSteppedLayerCount; ++l) {
    const SteppedLayerResult& x = a.value().layers[l];
    const SteppedLayerResult& y = b.value().layers[l];
    REQUIRE(x.windows.size() == y.windows.size());
    for (std::size_t w = 0; w < x.windows.size(); ++w) {
      CHECK(x.windows[w].reference == y.windows[w].reference);
      CHECK(x.windows[w].true_value == y.windows[w].true_value);
      CHECK(x.windows[w].check == y.windows[w].check);
    }
    CHECK(x.global.reference == y.global.reference);
    CHECK(x.global.true_value == y.global.true_value);
  }
}

namespace {

// A project definition of the bundled rule-set id with MET1 bounded at 0.65
// (window and whole chip), as the "Project override" scenario has it.
constexpr const char* kProjectRules = R"({"schema": 1, "family": "sky130", "rule_sets": [
  {"id": "sky130-checkdensity", "pdks": ["sky130A"], "default": true, "kind": "check-density",
   "rules": [{"id": "MET1", "layer": "m1_all", "scope": "window", "window_um": 700, "step_um": 70,
              "min": 0.35, "max": 0.65, "source": {"file": "project", "ref": "local"}},
             {"id": "MET1.global", "layer": "m1_all", "scope": "global",
              "min": 0.35, "max": 0.65, "source": {"file": "project", "ref": "local"}}]}]})";

RuleSet project_rules() {
  diag::Outcome<CatalogFile> file = parse_catalog_json(kProjectRules, "project:fill.json", Limits{});
  REQUIRE(file.ok());
  REQUIRE(file.value().rule_sets.size() == 1);
  return file.value().rule_sets.front();
}

}  // namespace

TEST_CASE("Project override: the stepped check applies the project bounds", "[cap:tapeout-fill-and-density][req:Fill recipe and rule-set data]") {
  // Regression: the stepped check used compiled-in bounds and ignored the
  // rule set, so a project's MET1 max of 0.65 could not apply.
  const RuleSet rules = project_rules();
  const SteppedBounds bounds = stepped_bounds(rules);
  CHECK(bounds.window[kMet1].max == 0.65);
  CHECK(bounds.global[kMet1].max == 0.65);
  CHECK(bounds.rule_set == "sky130-checkdensity");
  CHECK(bounds.origin == "project:fill.json");
  // The project set is the whole definition: layers it does not bound are
  // measured only.
  CHECK(bounds.window[kFom].informational());
  CHECK(bounds.global[kFom].informational());

  const SteppedShape s = stepped_shape(Rect{0, 0, 700, 700}, kStep, kStep);
  const std::vector<SteppedTile> tiles = uniform_tiles(s, kMet1, 0.62);
  const SteppedResult bundled = aggregate_stepped(s, tiles);
  CHECK(bundled.layers[kMet1].windows[0].check == BoundCheck::above);
  CHECK_FALSE(bundled.layers[kMet1].pass);
  CHECK_FALSE(bundled.pass);
  CHECK(bundled.bounds.origin.empty());

  const SteppedResult project = aggregate_stepped(s, tiles, bounds);
  CHECK(project.layers[kMet1].windows[0].check == BoundCheck::pass);
  CHECK(project.layers[kMet1].global.check == BoundCheck::pass);
  CHECK(project.layers[kMet1].pass);
  CHECK(project.pass);
  CHECK(project.bounds.origin == "project:fill.json");
  CHECK(stepped_error_line(project.bounds.window[kMet1], BoundCheck::above) == "***Error:  MET1 Density > 65%");
}

TEST_CASE("Bounds from the rule set in use",
          "[cap:tapeout-fill-and-density][req:sky130 stepped density check]") {
  RuleSet rules = project_rules();
  for (DensityRule& r : rules.rules) {
    r.max = 0.455;  // below the fixture's 0.5
  }
  DensityFixture f;
  db::CellDef& top = f.cell("chip");
  f.background(top, Rect{0, 0, 700, 700});
  f.half_metal1(top, Rect{0, 0, 700, 700}, 70);
  SteppedRequest req = request(f, top);
  req.rules = &rules;
  const diag::Outcome<SteppedResult> r = stepped_check(req);
  REQUIRE(r.ok());
  const SteppedLayerResult& met1 = r.value().layers[kMet1];
  CHECK(met1.windows[0].check == BoundCheck::above);
  CHECK(met1.global.check == BoundCheck::above);
  CHECK_FALSE(r.value().pass);
  CHECK(stepped_error_line(r.value().bounds.window[kMet1], BoundCheck::above) ==
        "***Error:  MET1 Density > 45.5%");
  // FOM is empty but has no bound in this set.
  CHECK(r.value().layers[kFom].pass);
}

TEST_CASE("A non-blocking rule leaves its layer unbounded", "[cap:tapeout-fill-and-density][req:Density rule sets]") {
  RuleSet rules = project_rules();
  rules.rules.front().blocking = false;
  const SteppedBounds bounds = stepped_bounds(rules);
  CHECK(bounds.window[kMet1].informational());
  CHECK(bounds.global[kMet1].max == 0.65);
}

}  // namespace hefesto::tapeout::fill::test
