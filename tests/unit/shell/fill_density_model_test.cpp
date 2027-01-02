// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Fill & Density panel's view model and long operation
// (openspec/changes/m13-tapeout-fill task 10.2): options and the command
// lines they make, the status chip, the rule rows, the failing windows with
// "Navigate to failing window", and the run state with Cancel.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../src/shell/desktop/src/fill_density_job.hpp"
#include "../../../src/shell/desktop/src/fill_density_model.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"

namespace fill = hefesto::tapeout::fill;
namespace db = hefesto::db;
using namespace hefesto::shell;

namespace {

constexpr const char* kCommands = "[cap:tapeout-fill-and-density][req:Fill and density commands]";
constexpr const char* kReport = "[cap:tapeout-fill-and-density][req:Density report]";
constexpr const char* kStale = "[cap:tapeout-fill-and-density][req:Fill staleness]";
constexpr const char* kDecks = "[cap:tapeout-fill-and-density][req:KLayout density decks]";
constexpr const char* kInProcess = "[cap:tapeout-fill-and-density][req:In-process execution on every platform]";

FillDensityModel model_for(const std::string& pdk) {
  fill::CatalogSources sources;
  sources.pdk_variant = pdk;
  auto catalog = fill::load_catalog(sources, fill::Limits{});
  REQUIRE(catalog.ok());
  return FillDensityModel{FillDensityInput{pdk, std::move(catalog).value()}};
}

/// MET3 (window, two of three windows fail), POLY (no bounds), a precheck
/// rule whose unmerged sum would fail, and a rule stopped at a limit.
std::shared_ptr<fill::DensityReport> sample_report() {
  auto r = std::make_shared<fill::DensityReport>();
  r->boundary_source = "FIXED_BBOX";
  r->boundary = db::Rect{0, 0, 100'000, 90'000};
  r->um_per_unit = 0.01;
  fill::RuleResult met3;
  met3.rule_id = "MET3";
  met3.scope = fill::RuleScope::window;
  met3.min = 0.35;
  met3.max = 0.60;
  met3.pass = false;
  met3.windows = {{db::Rect{0, 0, 70'000, 70'000}, 0.312, 0.312, 0.318, true, false},
                  {db::Rect{7'000, 0, 77'000, 70'000}, 0.45, 0.45, 0.45, false, true},
                  {db::Rect{14'000, 7'000, 84'000, 77'000}, 0.625, 0.625, 0.625, false, false}};
  fill::RuleResult poly;
  poly.rule_id = "POLY";
  poly.global_value = 0.12;
  poly.blocking = false;
  fill::RuleResult m4;
  m4.rule_id = "m4.pd.1d";
  m4.max = 0.60;
  m4.global_value = 0.55;
  m4.unmerged_value = 0.607;
  m4.native_not_signoff = true;
  fill::RuleResult stopped;
  stopped.rule_id = "tiny";
  stopped.scope = fill::RuleScope::window;
  stopped.min = 0.1;
  stopped.pass = false;
  stopped.stopped = hefesto::diag::make("TAPEOUT-DENSITY-007", "too many windows");
  r->rules = {met3, poly, m4, stopped};
  r->pass = false;
  return r;
}

}  // namespace

TEST_CASE("the panel offers the PDK's recipes and makes the fillgen line", kCommands) {
  FillDensityModel m = model_for("sky130A");
  REQUIRE(m.recipe_index().has_value());
  CHECK(m.recipes()[*m.recipe_index()].id == "sky130-fill");
  CHECK(m.recipes()[*m.recipe_index()].pdk_default);
  CHECK(m.fill_command() == "fillgen run -recipe sky130-fill");
  REQUIRE(m.gds_layers_apply());
  m.set_gds_layers(fill::GdsLayers::x28);
  m.set_keep(true);
  CHECK(m.fill_command() == "fillgen run -recipe sky130-fill -gds_layers x28 -keep");
  REQUIRE(m.clamp_applies());
  REQUIRE(m.set_clamp(fill::Clamp::extent));  // keeps the other options
  CHECK(m.fill_command() == "fillgen run -recipe sky130-fill-extent -gds_layers x28 -keep");
  CHECK_FALSE(m.select_recipe(99));
}

TEST_CASE("options a recipe does not have are not offered", kCommands) {
  FillDensityModel m = model_for("ihp-sg13g2");
  CHECK_FALSE(m.clamp_applies());
  CHECK_FALSE(m.gds_layers_apply());
  CHECK_FALSE(m.keep_applies());
  CHECK_FALSE(m.set_clamp(fill::Clamp::extent));
  m.set_gds_layers(fill::GdsLayers::x28);
  m.set_keep(true);
  CHECK(m.fill_command() == "fillgen run -recipe ihp-native");
  CHECK(m.density_command() == "density check -rules ihp-density");
}

TEST_CASE("a PDK without fill data offers no command", kCommands) {
  FillDensityModel m{FillDensityInput{"unknown", {}}};
  CHECK(m.recipes().empty());
  CHECK(m.fill_command().empty());
  CHECK(m.density_command().empty());
}

TEST_CASE("the status chip and the stale banner", kStale) {
  FillDensityModel m = model_for("sky130A");
  CHECK(m.status_chip().text == "No fill");
  m.set_fill_status(fill::FillStatus::current);
  CHECK(m.status_chip().tone == FillTone::success);
  CHECK_FALSE(m.stale_banner());
  m.set_fill_status(fill::FillStatus::stale);
  CHECK(m.status_chip().text == "Fill stale");
  CHECK(m.status_chip().code == "TAPEOUT-FILLGEN-008");
  CHECK(m.stale_banner());
}

TEST_CASE("the rule rows show value, bound, result and notes", kReport) {
  FillDensityModel m = model_for("sky130A");
  CHECK(m.rule_rows().empty());
  m.set_report(sample_report());
  CHECK(m.boundary_text() == "FIXED_BBOX · 1000.000 × 900.000 µm");
  CHECK(m.failing_rules() == 2);
  const auto rows = m.rule_rows();
  REQUIRE(rows.size() == 4);
  CHECK(rows[0].scope == "window");
  CHECK(rows[0].value == "0.312 ref · 0.318 true");  // the window farthest outside
  CHECK(rows[0].bound == "0.35 – 0.60");
  CHECK(rows[0].result == "2 windows fail");
  CHECK(rows[0].tone == FillTone::error);
  CHECK(rows[1].bound == "—");  // POLY (Q-TAPEOUT-16)
  CHECK(rows[1].result == "informational");
  CHECK(rows[1].tone == FillTone::neutral);
  CHECK(rows[2].bound == "≤ 0.60");
  CHECK(rows[2].result == "pass");
  CHECK(rows[2].native_not_signoff);
  CHECK(rows[2].note == "unmerged sum 0.607 would fail (TAPEOUT-DENSITY-006); merged area decides");
  CHECK(rows[3].result == "stopped");
  CHECK(rows[3].value == "—");
  CHECK(rows[3].note == "TAPEOUT-DENSITY-007: too many windows");
}

TEST_CASE("a rule that fails at its exclusive bound, and one that is not measured", kReport) {
  auto report = std::make_shared<fill::DensityReport>();
  report->um_per_unit = 0.01;
  fill::RuleResult at;  // M1Fil.k of TAPEOUT-FILL-DEN-07 (Q-TAPEOUT-341)
  at.rule_id = "M1Fil.k";
  at.scope = fill::RuleScope::window;
  at.max = 0.75;
  at.exclusive = true;
  at.pass = false;
  at.windows = {{db::Rect{0, 0, 80'000, 80'000}, 0.5, 0.5, 0.5, false, true},
                {db::Rect{20'000, 0, 100'000, 80'000}, 0.75, 0.75, 0.75, false, false}};
  fill::RuleResult slit;
  slit.rule_id = "Slt.i_M1";
  slit.scope = fill::RuleScope::region;
  slit.checked = false;
  slit.blocking = false;
  report->rules = {at, slit};
  FillDensityModel m = model_for("sky130A");
  m.set_report(report);
  const auto rows = m.rule_rows();
  REQUIRE(rows.size() == 2);
  CHECK(rows[0].bound == "< 0.75");
  CHECK(rows[0].value == "0.750 ref · 0.750 true");  // the failing window, not the lowest one
  CHECK(rows[0].result == "1 window fails");
  CHECK(rows[1].result == "not measured");
  CHECK(rows[1].tone == FillTone::neutral);
}

TEST_CASE("imported KLayout values stand next to the native ones", kDecks) {
  FillDensityModel m = model_for("sky130A");
  m.set_report(sample_report());
  CHECK_FALSE(m.rule_rows()[2].imported.has_value());
  m.set_imported({{"m4.pd.1d", 0.5512}});
  CHECK(m.rule_rows()[2].imported == "0.551");
  CHECK(m.rule_rows()[2].imported_differs);
  CHECK_FALSE(m.rule_rows()[0].imported.has_value());  // not a KLayout-defined rule
  m.set_imported({{"m4.pd.1d", 0.5505}});
  CHECK_FALSE(m.rule_rows()[2].imported_differs);
  m.set_imported({{"other", 0.1}});
  CHECK(m.rule_rows()[2].imported == "not in run");
}

TEST_CASE("Navigate to failing window", kReport) {
  FillDensityModel m = model_for("sky130A");
  m.set_report(sample_report());
  CHECK(m.failing_windows().empty());  // no rule selected
  REQUIRE(m.select_rule(0));
  const auto windows = m.failing_windows();
  REQUIRE(windows.size() == 2);
  CHECK(windows[0].corner == "(0.000, 0.000) µm");
  CHECK(windows[0].verdict == "below 0.35");
  CHECK(windows[0].differs);
  CHECK(windows[1].value == "0.625");
  CHECK(windows[1].verdict == "above 0.60");
  const auto focus = m.select_window(0);
  REQUIRE(focus.has_value());
  CHECK(focus->window == db::Rect{0, 0, 70'000, 70'000});
  CHECK(focus->coverage == "MET3 0.312 (true window 0.318), below 0.35");
  CHECK(m.selected_window() == 0U);
  CHECK_FALSE(m.select_window(2).has_value());
  m.set_report(sample_report());  // a new run clears the selection
  CHECK_FALSE(m.selected_rule().has_value());
  CHECK_FALSE(m.selected_window().has_value());
  CHECK_FALSE(m.select_rule(4));
}

TEST_CASE("one fill or density run at a time, with progress and Cancel", kInProcess) {
  std::vector<std::string> posted;
  std::function<void(FillJobOutcome)> done;
  std::optional<double> fraction;
  int cancels = 0;
  FillDensityJob job{FillJobPorts{
      [&](const std::string& line, std::function<void(FillJobOutcome)> end) {
        posted.push_back(line);
        done = std::move(end);
      },
      [&] { return fraction; }, [&] { ++cancels; }}};
  CHECK_FALSE(job.card().has_value());
  CHECK_FALSE(job.cancel());
  CHECK_FALSE(job.start(FillJobKind::fill, "", {}));
  int finished = 0;
  const bool started = job.start(FillJobKind::fill, "fillgen run", [&](const FillJobOutcome& o) {
    ++finished;
    CHECK(o.result == "fail");
    CHECK_FALSE(job.active());
  });
  REQUIRE(started);
  CHECK_FALSE(job.start(FillJobKind::density, "density check", {}));
  CHECK(posted == std::vector<std::string>{"fillgen run"});
  CHECK(job.card()->title == "Generating fill");
  CHECK_FALSE(job.card()->percent.has_value());
  fraction = 0.429;
  CHECK(job.card()->percent == 42);
  CHECK(job.cancel());
  CHECK_FALSE(job.cancel());  // once
  CHECK(cancels == 1);
  CHECK_FALSE(job.card()->cancel_enabled);
  CHECK(job.card()->note == "Stopping: the previous fill is unchanged");
  done(FillJobOutcome{true, "fail", {}});
  CHECK(finished == 1);
  CHECK_FALSE(job.card().has_value());
  CHECK(job.last()->ok);
  REQUIRE(job.start(FillJobKind::density, "density check", {}));
  CHECK(job.card()->cancel_enabled);  // a new run starts uncancelled
}

TEST_CASE("a run that ends after the panel closed is ignored", kInProcess) {
  std::function<void(FillJobOutcome)> done;
  bool called = false;
  {
    FillDensityJob job{FillJobPorts{
        [&](const std::string&, std::function<void(FillJobOutcome)> end) { done = std::move(end); }, {}, {}}};
    REQUIRE(job.start(FillJobKind::clear, "fillgen clear", [&](const FillJobOutcome&) { called = true; }));
  }
  done(FillJobOutcome{true, "none", {}});
  CHECK_FALSE(called);
}
