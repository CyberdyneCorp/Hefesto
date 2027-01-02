// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// check() over a layout (tasks.md 6.3-6.5): native rule sets measured from
// the session's current output style, with boundary selection, global rules
// on the merged area plus the unmerged sum, window rules with the IHP backup
// windows, the window cap, cancellation and the "native (not sign-off)"
// label; a check-density rule set goes through the stepped check.
//
// The fixture's `gdsii` style writes nwell as the 235/4 boundary, m1 as
// 68/20, m2 as 69/20 and m3 as 41/28 (standing in for met2 fill); scale
// factor 1 and expander 1, so one internal unit is 10 nm.
//
// Owner: RULES.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "density_fixture.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/density/stepped.hpp"
#include "hefesto/tapeout/fill/report/report.hpp"

namespace fill = hefesto::tapeout::fill;
namespace db = hefesto::db;
namespace mask = hefesto::mask;
using hefesto::tapeout::fill::test::DensityFixture;

namespace {

constexpr const char* kRules = "[cap:tapeout-fill-and-density][req:Density rule sets]";
constexpr const char* kDecks = "[cap:tapeout-fill-and-density][req:KLayout density decks]";
constexpr const char* kLimits = "[cap:tapeout-fill-and-density][req:Fill and density input limits]";

constexpr fill::Nm kNmPerUnit = 10;

struct NativeFixture : DensityFixture {
  NativeFixture() {
    mask::OutputStyle s;
    s.name = "gdsii";
    s.scale.scale_factor = 1;
    layer(s, "BOUND", nwell, 235, 4);
    layer(s, "MET1", metal[0], 68, 20);
    layer(s, "MET2", metal[1], 69, 20);
    layer(s, "MET2FILL", metal[2], 41, 28);
    s.radius = s.compute_halo();
    auto shared = std::make_shared<const mask::OutputStyle>(s);
    ed.mask.output_styles.styles = {shared};
    ed.mask.output_styles.base = {shared};
    ed.mask.output_styles.current = 0;
  }

  static void layer(mask::OutputStyle& s, std::string name, hefesto::tech::TileType type, int l, int d) {
    add(s, std::move(name), type);
    s.layers.back().gds = mask::GdsLayer{l, d};
  }
};

fill::RuleSet precheck() {
  fill::RuleSet set;
  set.id = "sky130-precheck";
  set.pdks = {"sky130A"};
  set.kind = fill::RuleSetKind::native;
  set.boundary = {{"prBoundary", {235, 4}}};
  set.origin = "test";
  fill::DensityRule m2;
  m2.id = "m2.pd.1d";
  m2.layer = "69/0-4,6-9,11-43,45-* + 41/28";
  m2.max = 0.60;
  set.rules.push_back(m2);
  return set;
}

fill::DensityRule window_rule(std::string id, std::string layer, fill::Nm size_units, fill::Nm step_units) {
  fill::DensityRule r;
  r.id = std::move(id);
  r.layer = std::move(layer);
  r.scope = fill::RuleScope::window;
  r.window = size_units * kNmPerUnit;
  r.step = step_units * kNmPerUnit;
  return r;
}

fill::DensityReport run(const NativeFixture& f, const db::CellDef& top, const fill::RuleSet& rules,
                        fill::RunControls controls = {}) {
  fill::DensityRequest request;
  request.session = &f.ed;
  request.top = &top;
  request.rules = &rules;
  request.controls = std::move(controls);
  auto report = fill::check(request);
  INFO((report.ok() ? std::string{} : report.error().text));
  REQUIRE(report.ok());
  return std::move(report).value();
}

bool has_note(const fill::DensityReport& r, std::string_view code) {
  return std::any_of(r.notes.begin(), r.notes.end(), [&](const auto& d) { return d.code == code; });
}

}  // namespace

TEST_CASE("sky130 met2 over-density, end to end", kRules) {
  NativeFixture f;
  db::CellDef& top = f.cell("chip");
  f.paint(top, f.nwell, db::Rect{0, 0, 1000, 1000});
  f.paint(top, f.metal[1], db::Rect{0, 0, 620, 1000});
  const fill::DensityReport r = run(f, top, precheck());
  CHECK(r.boundary_source == "prBoundary");
  CHECK(r.boundary == db::Rect{0, 0, 1000, 1000});
  REQUIRE(r.rules.size() == 1);
  REQUIRE(r.rules[0].global_value.has_value());
  CHECK(*r.rules[0].global_value == Catch::Approx(0.62));
  CHECK_FALSE(r.rules[0].pass);
  CHECK_FALSE(r.pass);
  CHECK(has_note(r, fill::codes::kDensityViolation));
  CHECK(r.um_per_unit == Catch::Approx(0.01));
}

TEST_CASE("Unmerged sum informational, end to end", kRules) {
  NativeFixture f;
  db::CellDef& top = f.cell("chip");
  f.paint(top, f.nwell, db::Rect{0, 0, 1000, 1000});
  f.paint(top, f.metal[1], db::Rect{0, 0, 400, 1000});   // met2 0.40
  f.paint(top, f.metal[2], db::Rect{300, 0, 550, 1000});  // met2 fill 0.25, 0.10 over met2
  const fill::DensityReport r = run(f, top, precheck());
  const fill::RuleResult& m2 = r.rules[0];
  CHECK(*m2.global_value == Catch::Approx(0.55));
  CHECK(m2.pass);
  REQUIRE(m2.unmerged_value.has_value());
  CHECK(*m2.unmerged_value == Catch::Approx(0.65));
  CHECK(has_note(r, fill::codes::kUnmergedVerdict));
  CHECK(r.pass);
}

TEST_CASE("IHP edge window, end to end", kRules) {
  NativeFixture f;
  db::CellDef& top = f.cell("chip");
  f.paint(top, f.nwell, db::Rect{0, 0, 1000, 1000});
  f.paint(top, f.metal[0], db::Rect{0, 0, 200, 1000});
  fill::RuleSet set = precheck();
  set.id = "ihp-density";
  set.pdks = {"ihp-sg13g2"};
  fill::DensityRule afil = window_rule("AFil.g2", "68/20", 800, 400);
  afil.min = 0.25;
  set.rules = {afil};
  const fill::DensityReport r = run(f, top, set);
  const auto& windows = r.rules[0].windows;
  REQUIRE(windows.size() == 3);  // no (0, 0) window (Q-TAPEOUT-248)
  CHECK(windows[0].window == db::Rect{200, 0, 1000, 800});  // the backup column ends at 1000
  CHECK(windows[1].window == db::Rect{0, 200, 800, 1000});
  CHECK(windows[2].window == db::Rect{200, 200, 1000, 1000});
  CHECK(windows[1].value == Catch::Approx(0.25));
  CHECK(windows[1].pass);  // inclusive bound
  CHECK(windows[0].value == 0.0);
  CHECK_FALSE(windows[0].pass);
  CHECK_FALSE(r.rules[0].pass);
}

TEST_CASE("Window at an exclusive bound, end to end", kRules) {
  // TAPEOUT-FILL-DEN-07: the IHP deck reports M1Fil.k at exactly 0.75.
  for (const bool exclusive : {false, true}) {
    NativeFixture f;
    db::CellDef& top = f.cell("chip");
    f.paint(top, f.nwell, db::Rect{0, 0, 800, 800});
    f.paint(top, f.metal[0], db::Rect{0, 0, 600, 800});
    fill::RuleSet set = precheck();
    fill::DensityRule rule = window_rule("M1Fil.k", "68/20", 800, 400);
    rule.max = 0.75;
    rule.exclusive = exclusive;
    set.rules = {rule};
    const fill::DensityReport r = run(f, top, set);
    REQUIRE(r.rules[0].windows.size() == 1);
    CHECK(r.rules[0].windows[0].value == 0.75);
    CHECK(r.rules[0].windows[0].pass == !exclusive);
    CHECK(r.pass == !exclusive);
    CHECK((fill::to_json(r).find("\"exclusive\": true") != std::string::npos) == exclusive);
  }
}

TEST_CASE("IHP chip of one whole window", kRules) {
  // Q-TAPEOUT-248: the deck's 1 x 1 base grid reports nothing next to a
  // backup window; without one it is measured, as other PDKs always are.
  struct Expect {
    const char* pdk;
    db::Coord side;
    std::size_t windows;
  };
  for (const Expect& e : {Expect{"ihp-sg13g2", 1000, 3}, Expect{"ihp-sg13g2", 800, 1}, Expect{"ihp-sg13g2", 1200, 4},
                          Expect{"sky130A", 1000, 4}}) {
    INFO(e.pdk << " " << e.side);
    NativeFixture f;
    db::CellDef& top = f.cell("chip");
    f.paint(top, f.nwell, db::Rect{0, 0, e.side, e.side});
    fill::RuleSet set = precheck();
    set.pdks = {e.pdk};
    set.rules = {window_rule("w", "68/20", 800, 400)};
    CHECK(run(f, top, set).rules[0].windows.size() == e.windows);
  }
}

TEST_CASE("Too many windows, end to end", kLimits) {
  // Spec scenario: a 1 um window and step on a 10 mm x 10 mm die stops that
  // rule with TAPEOUT-DENSITY-007 before any window; the others still run.
  NativeFixture f;
  db::CellDef& top = f.cell("chip");
  f.paint(top, f.nwell, db::Rect{0, 0, 1'000'000, 1'000'000});
  f.paint(top, f.metal[1], db::Rect{0, 0, 500'000, 1'000'000});
  fill::RuleSet set = precheck();
  set.rules.insert(set.rules.begin(), window_rule("tiny", "69/20", 100, 100));
  const fill::DensityReport r = run(f, top, set);
  REQUIRE(r.rules.size() == 2);
  REQUIRE(r.rules[0].stopped.has_value());
  CHECK(r.rules[0].stopped->code == fill::codes::kDensityLimit);
  CHECK(r.rules[0].windows.empty());
  CHECK(*r.rules[1].global_value == Catch::Approx(0.5));
  CHECK(r.rules[1].pass);
}

TEST_CASE("IHP native density on iPadOS", kDecks) {
  // Spec scenario: every IHP rule has a native value labelled "native (not
  // sign-off)" and none is marked signed off. The core is the same on every
  // platform; only the shape cap differs (default_max_shapes(true)).
  NativeFixture f;
  db::CellDef& top = f.cell("chip");
  f.paint(top, f.nwell, db::Rect{0, 0, 1000, 1000});
  fill::RuleSet set = precheck();
  set.pdks = {"ihp-sg13g2"};
  set.rules.push_back(window_rule("M1Fil.h", "68/20", 800, 400));
  fill::RunControls controls;
  controls.limits.max_shapes = fill::default_max_shapes(true);
  const fill::DensityReport r = run(f, top, set, controls);
  for (const fill::RuleResult& rule : r.rules) {
    INFO(rule.rule_id);
    CHECK(rule.native_not_signoff);
  }
  CHECK(has_note(r, fill::codes::kNativeNotSignoff));
}

TEST_CASE("Region rule listed, not measured", kRules) {
  NativeFixture f;
  db::CellDef& top = f.cell("chip");
  f.paint(top, f.nwell, db::Rect{0, 0, 1000, 1000});
  fill::RuleSet set = precheck();
  fill::DensityRule dcf;
  dcf.id = "DCF.1a";
  dcf.layer = "22/0 + 22/4";
  dcf.scope = fill::RuleScope::region;
  dcf.blocking = false;
  set.rules.push_back(dcf);
  const fill::DensityReport r = run(f, top, set);
  CHECK(r.rules[0].checked);
  CHECK_FALSE(r.rules[1].checked);
  CHECK(r.pass);  // the measured rule's verdict
  CHECK(fill::unmeasured_rules(r) == "DCF.1a");
  // No report reads as a pass of the rule: the JSON has no `pass` for it,
  // the table and a note name it.
  const std::string json = fill::to_json(r);
  const std::size_t at = json.find("\"DCF.1a\"");
  REQUIRE(at != std::string::npos);
  const std::string rule = json.substr(at, json.find('}', at) - at);
  CHECK(rule.find("\"checked\": false") != std::string::npos);
  CHECK(rule.find("\"result\": \"not measured\"") != std::string::npos);
  CHECK(rule.find("\"pass\"") == std::string::npos);
  const std::string table = fill::to_table(r);
  CHECK(table.find("not measured (region rule)") != std::string::npos);
  CHECK(table.find("Verdict: PASS of the measured rules; not measured: DCF.1a\n") != std::string::npos);
  CHECK(std::any_of(r.notes.begin(), r.notes.end(),
                    [](const auto& d) { return d.text.starts_with("Not measured: DCF.1a;"); }));
  CHECK(fill::unmeasured_rules(run(f, top, precheck())).empty());
}

TEST_CASE("No boundary layer, end to end", "[cap:tapeout-fill-and-density][req:Density boundary selection]") {
  NativeFixture f;
  db::CellDef& top = f.cell("chip");
  f.paint(top, f.metal[1], db::Rect{0, 0, 300, 1000});
  f.paint(top, f.metal[0], db::Rect{0, 0, 1000, 1000});
  const fill::DensityReport r = run(f, top, precheck());
  CHECK(r.boundary_source == "bbox");
  CHECK(has_note(r, fill::codes::kBoundaryFallback));
  CHECK(*r.rules[0].global_value == Catch::Approx(0.3));
}

TEST_CASE("a cancelled native check reports nothing", "[cap:tapeout-fill-and-density][req:In-process execution on every platform]") {
  NativeFixture f;
  db::CellDef& top = f.cell("chip");
  f.paint(top, f.nwell, db::Rect{0, 0, 1000, 1000});
  std::atomic<bool> cancel{true};
  fill::RuleSet set = precheck();
  fill::DensityRequest request;
  request.session = &f.ed;
  request.top = &top;
  request.rules = &set;
  request.controls.cancel = &cancel;
  const auto report = fill::check(request);
  REQUIRE_FALSE(report.ok());
  CHECK(report.error().code == fill::codes::kDensityCancelled);
}

TEST_CASE("a check-density rule set runs the stepped check", "[cap:tapeout-fill-and-density][req:sky130 stepped density check]") {
  DensityFixture f;
  db::CellDef& top = f.cell("chip");
  // check() takes the session's 70 um step: 7000 units at 10 nm per unit.
  f.background(top, db::Rect{0, 0, 70'000, 70'000});
  f.half_metal1(top, db::Rect{0, 0, 70'000, 70'000}, 7'000);
  f.select_density();
  fill::RuleSet set;
  set.id = "sky130-checkdensity";
  set.kind = fill::RuleSetKind::check_density;
  set.pdks = {"sky130A"};
  fill::DensityRequest request;
  request.session = &f.ed;
  request.top = &top;
  request.rules = &set;
  request.controls.threads = 1;
  const auto report = fill::check(request);
  INFO((report.ok() ? std::string{} : report.error().text));
  REQUIRE(report.ok());
  const fill::DensityReport& r = report.value();
  REQUIRE(r.stepped != nullptr);
  CHECK(r.rules.size() == 2 * fill::kSteppedLayerCount);
  CHECK(r.rules[3].rule_id == "MET1");
  REQUIRE(r.rules[3].windows.size() == 1);
  CHECK(r.rules[3].windows[0].value == Catch::Approx(0.5));
  CHECK(r.rules[3].windows[0].true_window.has_value());
  CHECK(r.rules[fill::kSteppedLayerCount + 3].rule_id == "MET1.global");
  CHECK(r.boundary_source == "bbox");
  CHECK(r.pdk == "sky130A");
  CHECK_FALSE(r.rules[1].blocking);  // POLY informational (Q-TAPEOUT-16)
}

TEST_CASE("Too small, end to end", "[cap:tapeout-fill-and-density][req:sky130 stepped density check]") {
  // Q-TAPEOUT-247: ON reports the measured tiles and the too-small note
  // (the command writes the log, then fails); OFF fails before measuring.
  for (const bool on : {true, false}) {
    INFO("magic-compat " << on);
    DensityFixture f(on);
    db::CellDef& top = f.cell("chip");
    f.background(top, db::Rect{0, 0, 50'000, 90'000});  // 500 x 900 um at 10 nm per unit
    f.select_density();
    fill::RuleSet set;
    set.id = "sky130-checkdensity";
    set.kind = fill::RuleSetKind::check_density;
    set.pdks = {"sky130A"};
    fill::DensityRequest request;
    request.session = &f.ed;
    request.top = &top;
    request.rules = &set;
    request.controls.threads = 1;
    const auto report = fill::check(request);
    if (!on) {
      REQUIRE_FALSE(report.ok());
      CHECK(report.error().code == "TAPEOUT-DENSITY-001");
      continue;
    }
    REQUIRE(report.ok());
    REQUIRE(report.value().stepped != nullptr);
    CHECK(report.value().stepped->too_small);
    CHECK(report.value().stepped->tiles.size() == 8 * 13);
    CHECK_FALSE(report.value().pass);
    CHECK(report.value().rules.empty());
    REQUIRE_FALSE(report.value().notes.empty());
    CHECK(report.value().notes.back().code == "TAPEOUT-DENSITY-001");
  }
}

