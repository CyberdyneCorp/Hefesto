// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Step directories, snapshots, progress and the watcher
// (openspec/changes/m10-digital-flow task 9.5; Q-DIGITAL-21, -66).
//
// Owner: RUN.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

#include "hefesto/digital/run/progress.hpp"
#include "digital_fixture.hpp"
#include "run/run_fixture.hpp"

namespace digital = hefesto::digital;
namespace run = hefesto::digital::run;
using hefesto::digital::test::RunWorld;
using hefesto::digital::test::write_file;

namespace {

/// A step directory `<name>` with its inputs, and outputs when `finished`.
void step(const std::filesystem::path& run_dir, const std::string& name, bool finished,
          const std::string& metrics = "{}") {
  write_file(run_dir / name / "state_in.json", "{}");
  if (finished) {
    write_file(run_dir / name / "state_out.json", "{\"metrics\": " + metrics + "}");
  }
}

std::string padded(int n) {
  return (n < 10 ? "0" : "") + std::to_string(n);
}

}  // namespace

TEST_CASE("Step directory naming", "[cap:digital-flow-run][req:Run directory layout]") {
  CHECK(run::step_slug("OpenROAD.GlobalRouting") == "openroad-globalrouting");
  CHECK(run::step_slug("OpenROAD.STAMidPNR-1") == "openroad-stamidpnr-1");
  CHECK(run::step_slug("Odb.Add PDN  Obstructions") == "odb-add-pdn-obstructions");
  CHECK(run::step_slug("Weird.Step$(x)") == "weird-stepx");
  const run::StepList* classic = run::bundled_steps("3.0.17", "Classic");
  REQUIRE(classic != nullptr);
  REQUIRE(classic->steps.size() == 80);
  CHECK(classic->steps[38].id == "OpenROAD.GlobalRouting");  // the 39th step
  CHECK(run::parse_step_dir("39-openroad-globalrouting") == std::make_pair(39, std::string{"openroad-globalrouting"}));
  CHECK_FALSE(run::parse_step_dir("final").has_value());
  CHECK_FALSE(run::parse_step_dir("hefesto-run.json").has_value());
  CHECK_FALSE(run::parse_step_dir("39-").has_value());

  RunWorld w;
  const auto dir = w.design / "runs" / "RUN_1";
  for (int i = 1; i <= 38; ++i) {
    step(dir, padded(i) + "-" + run::step_slug(classic->steps[static_cast<std::size_t>(i - 1)].id), true);
  }
  step(dir, "39-openroad-globalrouting", false);  // started
  write_file(dir / "hefesto-run.json", "{}");      // not a step directory
  auto snap = run::take_snapshot(w.fs, dir);
  REQUIRE(snap.ok());
  const run::RunProgress p = run::read_progress(snap.value(), classic);
  CHECK(p.current_ordinal == 39);
  CHECK(p.current_id == "OpenROAD.GlobalRouting");
  CHECK(p.finished == 38);
}

TEST_CASE("Progress fraction", "[cap:digital-flow-run][req:Progress reporting]") {
  const run::StepList* classic = run::bundled_steps("3.0.17", "Classic");
  REQUIRE(classic != nullptr);
  run::RunDirSnapshot snap;
  for (int i = 1; i <= 20; ++i) {
    snap.steps.push_back(
        {i, run::step_slug(classic->steps[static_cast<std::size_t>(i - 1)].id), "", true, true});
  }
  run::StepRestriction skipped;
  for (std::size_t i = 30; i < 34; ++i) {
    skipped.skip.push_back(classic->steps[i].id);
  }
  const run::RunProgress p = run::read_progress(snap, classic, skipped);
  REQUIRE(p.total == 80U);
  CHECK(p.skipped == 4);
  REQUIRE(p.fraction.has_value());
  CHECK(*p.fraction == 24.0 / 80.0);

  run::StepRestriction only;
  only.only = "Magic.DRC";
  CHECK(run::read_progress(run::RunDirSnapshot{}, classic, only).total == 1U);
  run::StepRestriction range;
  range.from = "Yosys.Synthesis";
  range.to = "OpenROAD.Floorplan";
  CHECK(run::read_progress(run::RunDirSnapshot{}, classic, range).total == 8U);
}

TEST_CASE("Indeterminate progress without a bundled step list", "[cap:digital-flow-run][req:Progress reporting]") {
  CHECK(run::bundled_steps("3.1.0", "Classic") == nullptr);
  CHECK(run::bundled_steps("3.0.17", "NoSuchFlow") == nullptr);
  run::RunDirSnapshot snap;
  snap.steps.push_back({1, "verilator-lint", "", true, true});
  const run::RunProgress p = run::read_progress(snap, nullptr);
  CHECK_FALSE(p.total.has_value());
  CHECK_FALSE(p.fraction.has_value());
  CHECK(p.finished == 1);
}

TEST_CASE("Gated-off steps count as skipped", "[cap:digital-flow-run][req:Progress reporting]") {
  // Q-DIGITAL-66: a step whose gating flag is false in resolved.json never
  // gets a directory (the spm fixture run has 76 of the Classic flow's 80).
  const run::StepList* classic = run::bundled_steps("3.0.17", "Classic");
  REQUIRE(classic != nullptr);
  run::RunDirSnapshot snap;
  snap.flags = {{"RUN_POST_GRT_DESIGN_REPAIR", false}, {"RUN_HEURISTIC_DIODE_INSERTION", false},
                {"RUN_POST_GRT_RESIZER_TIMING", false}, {"RUN_EQY", false}, {"RUN_CTS", true}};
  int ordinal = 0;
  for (const run::StepEntry& e : classic->steps) {
    const bool gated = e.id == "OpenROAD.RepairDesignPostGRT" || e.id == "Odb.HeuristicDiodeInsertion" ||
                       e.id == "OpenROAD.ResizerTimingPostGRT" || e.id == "Yosys.EQY";
    if (!gated) {
      ++ordinal;
      snap.steps.push_back({ordinal, run::step_slug(e.id), "", true, true});
    }
  }
  snap.has_final = snap.has_final_metrics = true;
  const run::RunProgress p = run::read_progress(snap, classic);
  CHECK(p.finished == 76);
  CHECK(p.skipped == 4);
  CHECK(p.fraction == 1.0);
}

TEST_CASE("Snapshots stop at the step-directory limit", "[cap:digital-flow-run][req:Flow input limits]") {
  RunWorld w;
  const auto dir = w.design / "runs" / "RUN_1";
  for (int i = 1; i <= 3; ++i) {
    step(dir, std::to_string(i) + "-s", true);
  }
  run::RunLimits small;
  small.step_dirs = 2;
  CHECK(run::take_snapshot(w.fs, dir, small).error().code == "DIGITAL-RUN-018");
  CHECK(run::take_snapshot(w.fs, w.design / "runs" / "none").value().steps.empty());  // not created yet
}

TEST_CASE("Watcher: log tail, counts, live metrics and step time", "[cap:digital-flow-run][req:Progress reporting]") {
  RunWorld w;
  const auto dir = w.design / "runs" / "RUN_1";
  write_file(dir / "flow.log", "Starting…\n");
  run::RunWatcher watcher{w.fs, *w.pacer, dir, run::bundled_steps("3.0.17", "Classic")};
  step(dir, "01-verilator-lint", true, "{\"design__lint_error__count\": 0}");
  write_file(dir / "warning.log", "w1\nw2\n");
  run::WatchUpdate u = watcher.poll();
  CHECK(u.progress.current_id == "Verilator.Lint");
  CHECK(u.warnings == 2);
  CHECK(u.errors == 0);
  CHECK(u.log_tail == "Starting…\n");
  REQUIRE(u.metrics.size() == 1);
  CHECK(u.metrics[0] == std::make_pair(std::string{"design__lint_error__count"}, std::string{"0"}));
  w.pacer->sleep_for(std::chrono::milliseconds{750});
  step(dir, "02-checker-linttimingconstructs", false);
  write_file(dir / "flow.log", "Starting…\nRunning 'Checker.LintTimingConstructs'…\n");
  write_file(dir / "warning.log", "w1\nw2\nw3\n");
  write_file(dir / "error.log", "e1\n");
  u = watcher.poll();
  CHECK(u.progress.current_ordinal == 2);
  CHECK(u.step_elapsed == std::chrono::milliseconds{0});
  CHECK(u.warnings == 3);
  CHECK(u.errors == 1);
  CHECK(u.log_tail.find("LintTimingConstructs") != std::string::npos);
  w.pacer->sleep_for(std::chrono::milliseconds{250});
  CHECK(watcher.poll().step_elapsed == std::chrono::milliseconds{250});
}

TEST_CASE("Watcher: live metrics with Python's Infinity and NaN", "[cap:digital-flow-run][req:Progress reporting]") {
  // Q-DIGITAL-80: LibreLane writes Infinity in state_out.json from the first
  // STA step; the live metrics keep it as text, with no note.
  RunWorld w;
  const auto dir = w.design / "runs" / "RUN_1";
  write_file(dir / "flow.log", "");
  run::RunWatcher watcher{w.fs, *w.pacer, dir, run::bundled_steps("3.0.17", "Classic")};
  write_file(dir / "01-magic-drc" / "state_in.json", "{}");
  write_file(dir / "01-magic-drc" / "state_out.json",
             hefesto::digital::test::read_file(
                 hefesto::digital::test::data("results/spm_run/runs/fixture/64-magic-drc/state_out.json")));
  const run::WatchUpdate u = watcher.poll();
  CHECK(u.notes.empty());
  REQUIRE_FALSE(u.metrics.empty());
  const auto it = std::find_if(u.metrics.begin(), u.metrics.end(), [](const auto& m) {
    return m.first == "timing__setup_r2r__ws__corner:nom_tt_025C_1v80";
  });
  REQUIRE(it != u.metrics.end());
  CHECK(it->second == "Infinity");
  w.pacer->sleep_for(std::chrono::milliseconds{750});
  step(dir, "02-misc-x", true, "{\"a\": NaN, \"b\": -Infinity, \"c\": \"text\"}");
  const run::WatchUpdate v = watcher.poll();
  CHECK(v.notes.empty());
  REQUIRE(v.metrics.size() == 3);
  CHECK(v.metrics[0].second == "NaN");
  CHECK(v.metrics[1].second == "-Infinity");
  CHECK(v.metrics[2].second == "\"text\"");
}
