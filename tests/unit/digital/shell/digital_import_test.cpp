// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Import Block sheet and the digital job host (openspec/changes/
// m10-digital-flow task 7.2, design D13; board docs/design/mockups/
// DigitalBlocks.dc.html pins 3-6): view correction re-planning, check
// results, the abstract-only notice, progress delivered on the UI thread
// while planning runs on a worker, cancel leaving the sheet unchanged, and
// iPad refusing import (DIGITAL-BLOCK-011). Headless over a fake service.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "fake_digital_service.hpp"
#include "hefesto/shell/digital_import_model.hpp"
#include "hefesto/shell/digital_job_host.hpp"

using namespace hefesto::shell::digital;
using hefesto::shell::digital::test::FakeDigitalService;
using hefesto::shell::digital::test::Gate;

#define IMPORT_REQ "[cap:digital-flow-block-import][req:Import sources]"
#define CHECKS_REQ "[cap:digital-flow-block-import][req:Name and geometry consistency checks]"
#define PLATFORM_REQ "[cap:digital-flow-block-import][req:Platform availability]"

namespace {

/// Plans the loose files spm.gds, spm.lef, spm.v; `spm.v` is inferred as
/// `nl` and takes an override's view.
PlanOutcome loose_plan(const ImportRequest& r) {
  ImportPlanView p;
  p.name = "spm";
  for (const std::string& f : r.files) {
    std::string inferred = f.ends_with(".gds") ? "gds" : f.ends_with(".lef") ? "lef" : f.ends_with(".v") ? "nl" : "";
    std::string view = inferred.empty() ? "skip" : inferred;
    for (const auto& [file, v] : r.view_overrides) {
      if (file == f) view = v;
    }
    p.views.push_back({f, inferred, view, ""});
  }
  const bool has_gds = std::any_of(p.views.begin(), p.views.end(), [](const PlannedView& v) { return v.view == "gds"; });
  p.abstract_only = !has_gds;
  for (const PlannedView& v : p.views) {
    if (v.view == "pnl") p.checks.push_back({3, Severity::warning, "pnl declares module spm_top"});
  }
  return PlanOutcome{p, {}, false};
}

/// Polls the host until the job ended (the UI thread's frames).
void run_frames(DigitalJobHost& host) {
  for (int i = 0; i < 5000 && host.busy(); ++i) {
    host.poll();
    std::this_thread::sleep_for(std::chrono::milliseconds{1});
  }
  host.poll();
}

void loose_files(DigitalImportModel& m) {
  m.set_source(ImportSourceKind::files);
  m.set_files({"spm.gds", "spm.lef", "spm.v"});
}

}  // namespace

TEST_CASE("the source fields build the echoed block import line", IMPORT_REQ) {
  FakeDigitalService s;
  DigitalJobHost host;
  DigitalImportModel m(s, host);
  m.set_path("runs/RUN 1/final");
  CHECK(m.command() == "block import {runs/RUN 1/final}");
  m.set_source(ImportSourceKind::macro);
  m.set_path("config.json");
  CHECK_FALSE(m.plan());  // the MACROS key is missing
  m.set_macro_key("sram_1k");
  CHECK(m.command() == "block import config.json -macro sram_1k");
  m.set_source(ImportSourceKind::files);
  m.set_files({"spm.gds", "spm.lef"});
  m.set_name("spm");
  CHECK(m.command() == "block import spm.gds spm.lef -name spm");
}

TEST_CASE("planning runs on a worker and its progress reaches the UI thread", IMPORT_REQ) {
  FakeDigitalService s;
  s.planner = loose_plan;
  Gate gate;
  s.gate = &gate;
  DigitalJobHost host;
  DigitalImportModel m(s, host);
  loose_files(m);
  std::vector<std::thread::id> progress_threads;
  REQUIRE(m.plan());
  CHECK(m.phase() == ImportPhase::planning);
  CHECK(host.busy());
  for (int i = 0; i < 5000 && !m.progress(); ++i) {
    host.poll();
    std::this_thread::sleep_for(std::chrono::milliseconds{1});
  }
  REQUIRE(m.progress());
  CHECK(m.progress_line() == "reading the source · 1 of 4 files");
  CHECK(progress_fraction(*m.progress()) == 0.25);
  CHECK(host.state()->label == "Importing block");
  CHECK_FALSE(m.plan());  // one job at a time
  gate.open();
  run_frames(host);
  CHECK(s.plan_thread != std::this_thread::get_id());
  CHECK(m.phase() == ImportPhase::planned);
  CHECK(m.progress_line().empty());
  CHECK(m.view_rows().size() == 3);
}

TEST_CASE("correcting a view re-plans and the checks follow the corrected plan", IMPORT_REQ) {
  FakeDigitalService s;
  s.planner = loose_plan;
  DigitalJobHost host;
  DigitalImportModel m(s, host);
  loose_files(m);
  REQUIRE(m.plan());
  run_frames(host);
  REQUIRE(m.view_rows()[2].view == "nl");
  CHECK(m.warning_count() == 0);
  CHECK(m.import_label() == "Import");
  REQUIRE(m.correct_view("spm.v", "pnl"));
  run_frames(host);
  CHECK(s.plan_count() == 2);
  CHECK(s.plan_requests.back().view_overrides ==
        std::vector<std::pair<std::string, std::string>>{{"spm.v", "pnl"}});
  const ImportViewRow row = m.view_rows()[2];
  CHECK(row.inferred == "nl");
  CHECK(row.view == "pnl");
  CHECK(row.corrected);
  CHECK(m.command() == "block import spm.gds spm.lef spm.v -view spm.v pnl");
  CHECK(m.check_lines()[2] == "▲ 3 pnl declares module spm_top");
  CHECK(m.import_label() == "Import with 1 warning");
  // Back to the inferred view drops the override.
  REQUIRE(m.correct_view("spm.v", "nl"));
  run_frames(host);
  CHECK(m.request().view_overrides.empty());
  CHECK_FALSE(m.view_rows()[2].corrected);
}

TEST_CASE("checks 1 and 2 stop the import; checks 3 to 5 are warnings", CHECKS_REQ) {
  FakeDigitalService s;
  s.planner = [](const ImportRequest& r) {
    PlanOutcome o = loose_plan(r);
    o.plan->checks = {{4, Severity::warning, "GDS extends 0.2 µm beyond the LEF box on the right side"}};
    return o;
  };
  DigitalJobHost host;
  DigitalImportModel m(s, host);
  loose_files(m);
  REQUIRE(m.plan());
  run_frames(host);
  const std::vector<std::string> lines = m.check_lines();
  REQUIRE(lines.size() == 5);
  CHECK(lines[0] == "● 1 LEF macro named like the block");
  CHECK(lines[3] == "▲ 4 GDS extends 0.2 µm beyond the LEF box on the right side");
  CHECK(m.can_import());
  REQUIRE(m.commit().ok);
  CHECK(s.commits.size() == 1);
  CHECK(m.phase() == ImportPhase::editing);

  s.planner = [](const ImportRequest& r) {
    PlanOutcome o = loose_plan(r);
    o.plan->checks = {{1, Severity::error, "no LEF MACRO named spm"}};
    o.plan->lef_macros = {"spm_core", "spm_io"};
    return o;
  };
  REQUIRE(m.plan());
  run_frames(host);
  CHECK(m.check_lines()[0] == "■ 1 no LEF MACRO named spm");
  CHECK(m.lef_macro_choices() == std::vector<std::string>{"spm_core", "spm_io"});
  CHECK_FALSE(m.can_import());
  CHECK_FALSE(m.commit().ok);
  CHECK(s.commits.size() == 1);
}

TEST_CASE("a refused plan shows its diagnostic and nothing can be imported", CHECKS_REQ) {
  FakeDigitalService s;
  s.planner = [](const ImportRequest&) {
    return PlanOutcome{std::nullopt, {{"DIGITAL-BLOCK-001", Severity::error, "a LEF view is required"}}, false};
  };
  DigitalJobHost host;
  DigitalImportModel m(s, host);
  loose_files(m);
  REQUIRE(m.plan());
  run_frames(host);
  CHECK(m.phase() == ImportPhase::refused);
  CHECK(m.finding_lines() == std::vector<std::string>{"■ DIGITAL-BLOCK-001 a LEF view is required"});
  CHECK_FALSE(m.can_import());
}

TEST_CASE("a plan with a LEF but no GDS shows the abstract-only notice", IMPORT_REQ) {
  FakeDigitalService s;
  s.planner = loose_plan;
  DigitalJobHost host;
  DigitalImportModel m(s, host);
  m.set_source(ImportSourceKind::files);
  m.set_files({"sram_1k.lef"});
  REQUIRE(m.plan());
  run_frames(host);
  const std::optional<std::string> notice = m.abstract_only_notice();
  REQUIRE(notice);
  CHECK(notice->starts_with("▲ DIGITAL-BLOCK-004 spm has a LEF view but no GDS: it imports abstract-only."));
  CHECK(m.finding_lines().front() == *notice);
  CHECK(m.can_import());  // a warning, not a refusal (Q-DIGITAL-5)
}

TEST_CASE("cancelling a plan leaves the sheet and the project unchanged", IMPORT_REQ) {
  FakeDigitalService s;
  s.planner = loose_plan;
  DigitalJobHost host;
  DigitalImportModel m(s, host);
  loose_files(m);
  REQUIRE(m.plan());
  run_frames(host);
  REQUIRE(m.phase() == ImportPhase::planned);
  const std::vector<ImportViewRow> before = m.view_rows();

  Gate gate;  // never opened: the worker waits until cancelled
  s.gate = &gate;
  REQUIRE(m.correct_view("spm.v", "pnl"));
  CHECK(m.phase() == ImportPhase::planning);
  CHECK(m.cancel());
  CHECK(host.state()->cancel_requested);
  run_frames(host);
  CHECK(m.phase() == ImportPhase::planned);
  CHECK(m.request().view_overrides.empty());  // the correction is undone with the plan
  CHECK(m.view_rows().size() == before.size());
  CHECK(m.view_rows()[2].view == "nl");
  CHECK(s.commits.empty());
  CHECK_FALSE(m.cancel());  // nothing runs
}

TEST_CASE("destroying the sheet while it plans cancels and joins the job", IMPORT_REQ) {
  FakeDigitalService s;
  s.planner = loose_plan;
  Gate gate;
  s.gate = &gate;
  DigitalJobHost host;
  {
    DigitalImportModel m(s, host);
    loose_files(m);
    REQUIRE(m.plan());
  }
  CHECK_FALSE(host.busy());
  CHECK(s.commits.empty());
}

TEST_CASE("on iPad the sheet refuses import with DIGITAL-BLOCK-011", PLATFORM_REQ) {
  FakeDigitalService s;
  s.planner = loose_plan;
  DigitalJobHost host;
  DigitalImportModel m(s, host, true);
  loose_files(m);
  CHECK_FALSE(m.available());
  CHECK(m.unavailable_text() == "◆ DIGITAL-BLOCK-011 Importing and updating blocks is available only in the desktop app.");
  CHECK_FALSE(m.plan());
  CHECK_FALSE(host.busy());
  const ServiceResult r = m.commit();
  CHECK_FALSE(r.ok);
  REQUIRE(r.findings.size() == 1);
  CHECK(r.findings[0].code == "DIGITAL-BLOCK-011");
  CHECK(s.plan_count() == 0);
}

TEST_CASE("job host: progress text, indeterminate progress and a throwing step", IMPORT_REQ) {
  CHECK(progress_text(Progress{"hashing a.gds", 0, 0}) == "hashing a.gds");
  CHECK_FALSE(progress_fraction(Progress{"x", 3, 0}));
  CHECK(progress_text(Progress{"", 2, 7}) == "2 of 7 files");
  DigitalJobHost host;
  bool ended = false;
  bool was_cancelled = false;
  REQUIRE(host.start(
      "boom", [](const ProgressSink&, const std::atomic<bool>&) { throw std::runtime_error("x"); }, nullptr,
      [&](bool cancelled) {
        ended = true;
        was_cancelled = cancelled;
      }));
  host.wait();
  CHECK(ended);
  CHECK(was_cancelled);
  CHECK_FALSE(host.busy());
}
