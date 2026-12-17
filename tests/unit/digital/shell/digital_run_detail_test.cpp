// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Runs window's Logs, Violations and Compare tabs (openspec/changes/
// m10-digital-flow task 13.3; board DigitalResults pins 3-5) over a fake
// FlowResultsService: paging, severity and text filters, follow mode;
// category filters, stepping and the zoom line; the comparison with the
// layout comparison disabled (Q-DIGITAL-29).
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "fake_flow_service.hpp"
#include "hefesto/shell/digital_run_detail_model.hpp"

using namespace hefesto::shell::digital;
using hefesto::shell::digital::test::FakeFlowResultsService;

#define LOG_REQ "[cap:digital-flow-results][req:Log viewer]"
#define MAP_REQ "[cap:digital-flow-results][req:Mapping results to layout]"
#define COMPARE_REQ "[cap:digital-flow-results][req:Comparing runs]"

namespace {

const RunHandle kRun{"/d/spm", "RUN_A"};

struct LogFixture {
  FakeFlowResultsService service;
  DigitalJobHost host;
  DigitalRunLogModel model{service, host};

  void open(const std::string& name = "flow.log") {
    model.set_run(kRun);
    REQUIRE(model.open(name));
    CHECK(model.loading());
    host.wait();
    CHECK_FALSE(model.loading());
  }
};

}  // namespace

TEST_CASE("Logs: the run's logs open off the UI thread and page by 200 lines", LOG_REQ) {
  LogFixture f;
  f.model.set_run(kRun);
  CHECK(f.model.logs() == f.service.log_names);
  CHECK_FALSE(f.model.open("missing.log"));  // not one of the run's logs
  f.open();
  CHECK(f.model.position_text() == "Lines 1–200 of 450");
  REQUIRE(f.model.lines().size() == DigitalRunLogModel::kPageLines);
  CHECK(f.model.lines()[0] == "  1   line 1");
  CHECK(f.model.lines()[9] == " 10 ▲ line 10");
  CHECK(f.model.next_page());
  CHECK(f.model.next_page());
  CHECK(f.model.position_text() == "Lines 401–450 of 450");
  CHECK_FALSE(f.model.next_page());
  CHECK(f.model.previous_page());
  CHECK(f.model.position_text() == "Lines 201–400 of 450");
  f.model.last_page();
  CHECK(f.model.position_text() == "Lines 251–450 of 450");
}

TEST_CASE("Logs: severity and text filters show the next matches", LOG_REQ) {
  LogFixture f;
  f.open();
  f.model.set_level(LogLevel::info, false);
  CHECK(f.model.filtered());
  // 450 lines: warnings every 10th (but not 25th), errors every 25th.
  const auto lines = f.model.lines();
  REQUIRE_FALSE(lines.empty());
  CHECK(lines[0] == " 10 ▲ line 10");
  CHECK(lines[1] == " 20 ▲ line 20");
  CHECK(lines[2] == " 25 ■ line 25");
  f.model.set_level(LogLevel::warning, false);
  CHECK(f.model.lines().size() == 18);  // errors only
  f.model.set_level(LogLevel::info, true);
  f.model.set_level(LogLevel::warning, true);
  f.model.set_text_filter("line 44");
  CHECK(f.model.lines() == std::vector<std::string>{" 44   line 44", "440 ▲ line 440", "441   line 441", "442   line 442",
                                                    "443   line 443", "444   line 444", "445   line 445",
                                                    "446   line 446", "447   line 447", "448   line 448",
                                                    "449   line 449"});
  CHECK(f.model.position_text() == "11 matching lines from line 1");
}

TEST_CASE("Logs: follow mode reads what the log grew by and shows the end", LOG_REQ) {
  LogFixture f;
  f.service.log_growth = {LogLineView{451, LogLevel::error, "ERROR late"}};
  f.open();
  f.model.set_follow(true);
  CHECK(f.model.position_text() == "Lines 251–450 of 450");
  f.model.refresh();
  CHECK(f.model.position_text() == "Lines 252–451 of 451");
  CHECK(f.model.lines().back() == "451 ■ ERROR late");
}

TEST_CASE("Logs: follow mode with a filter shows matching lines the log grew by", LOG_REQ) {
  // Review of PR #197: a filtered last page shorter than a page was never
  // re-read, so new matching lines never appeared in follow mode.
  LogFixture f;
  f.service.log_growth = {LogLineView{451, LogLevel::error, "ERROR late"}};
  f.open();
  f.model.set_level(LogLevel::info, false);
  f.model.set_level(LogLevel::warning, false);
  f.model.set_follow(true);
  REQUIRE(f.model.lines().size() == 18);  // errors only, one short page
  f.model.refresh();
  REQUIRE(f.model.lines().size() == 19);
  CHECK(f.model.lines().back() == "451 ■ ERROR late");
}

TEST_CASE("Logs: follow mode with a filter that matched nothing shows the first new match", LOG_REQ) {
  LogFixture f;
  f.service.log_growth = {LogLineView{451, LogLevel::error, "ERROR late"}};
  f.open();
  f.model.set_text_filter("ERROR");
  f.model.set_follow(true);
  CHECK(f.model.lines().empty());
  f.model.refresh();
  CHECK(f.model.lines() == std::vector<std::string>{"451 ■ ERROR late"});
}

TEST_CASE("Logs: an unreadable log shows its finding", LOG_REQ) {
  LogFixture f;
  f.open("05-yosys-jsonheader/yosys-jsonheader.log");
  CHECK(f.model.lines().empty());
  REQUIRE(f.model.finding_lines().size() == 1);
  CHECK(f.model.finding_lines()[0].find("DIGITAL-RESULT-001") != std::string::npos);
  CHECK(f.model.position_text().find("could not be read") != std::string::npos);
}

namespace {

ViolationReport sample_report() {
  ViolationReport r;
  r.items = {ViolationItem{"met1.2", "met1.2: spacing", ViolationArea{0, 0, 10, 10}},
             ViolationItem{"antenna", "antenna: net n1", std::nullopt},
             ViolationItem{"met1.2", "met1.2: spacing", ViolationArea{100, 50, 120, 70}},
             ViolationItem{"via.1", "via.1: size", ViolationArea{-30, -30, -10, -10}}};
  r.categories = {{"met1.2", 2}, {"antenna", 1}, {"via.1", 1}};
  r.findings = {Finding{"DIGITAL-RESULT-003", Severity::info, "the final DEF is needed to locate nets"}};
  return r;
}

struct ViolationFixture {
  FakeFlowResultsService service;
  DigitalJobHost host;
  DigitalViolationsModel model{service, host};

  ViolationFixture() {
    service.report_rows = {ReportRow{"drc.magic.rpt", "Magic DRC", "64-magic-drc", "/d/spm/runs/RUN_A/64/x"}};
    service.report = sample_report();
    model.set_run(kRun);
    REQUIRE(model.load(0));
    host.wait();
  }
};

}  // namespace

TEST_CASE("Violations: categories with counts, filters, stepping and the zoom line", MAP_REQ) {
  ViolationFixture f;
  CHECK_FALSE(f.model.load(3));  // no such report
  const auto cats = f.model.categories();
  REQUIRE(cats.size() == 3);
  CHECK(cats[0].category == "met1.2");
  CHECK(cats[0].count == 2);
  CHECK(f.model.summary_line() == "▲ 4 violations in 3 categories · 1 without a location");
  CHECK(f.model.finding_lines().size() == 1);
  CHECK(f.model.rows().size() == 4);
  // Next skips the violation without a location and wraps.
  CHECK(f.model.next());
  CHECK(f.model.selected() == 0U);
  CHECK(f.model.zoom_line() == "box values 0i 0i 10i 10i; findbox zoom");
  CHECK(f.model.next());
  CHECK(f.model.selected() == 2U);
  CHECK(f.model.next());
  CHECK(f.model.zoom_line() == "box values -30i -30i -10i -10i; findbox zoom");
  CHECK(f.model.next());
  CHECK(f.model.selected() == 0U);
  CHECK(f.model.previous());
  CHECK(f.model.selected() == 3U);
  // Hiding a category removes its rows and its violations from stepping.
  CHECK(f.model.set_visible("met1.2", false));
  CHECK_FALSE(f.model.set_visible("nope", false));
  CHECK(f.model.rows().size() == 2);
  CHECK(f.model.next());
  CHECK(f.model.selected() == 3U);
  CHECK(f.model.next());
  CHECK(f.model.selected() == 3U);  // the only located visible one
  f.model.select(1);
  CHECK(f.model.zoom_line().empty());  // listed without a location
}

TEST_CASE("Violations: a clean report says so", MAP_REQ) {
  FakeFlowResultsService service;
  service.report_rows = {ReportRow{"drc.magic.rpt", "Magic DRC", "64-magic-drc", "/x"}};
  DigitalJobHost host;
  DigitalViolationsModel model{service, host};
  model.set_run(kRun);
  REQUIRE(model.load(0));
  host.wait();
  CHECK(model.summary_line() == "● no violations in 0 categories");
  CHECK_FALSE(model.next());
}

TEST_CASE("Compare: two runs, a baseline, changed rows, layout comparison disabled", COMPARE_REQ) {
  FakeFlowResultsService service;
  ComparisonView view;
  view.tags = {"RUN_A", "RUN_B"};
  view.metrics = {ComparisonRow{"design__instance__count", {"1200", "1140"}, {"", "-60 (-5.00 %) better"}, true},
                  ComparisonRow{"magic__drc_error__count", {"0", "0"}, {"", "0 (0.00 %) same"}, false}};
  view.config = {"~ CLOCK_PERIOD: 10 → 12"};
  view.environment = {"librelane_version: 3.0.16 → 3.0.17"};
  view.layout_notice = "Layout comparison needs hefesto-collaboration-and-diff (Q-DIGITAL-29).";
  service.comparison = view;
  DigitalJobHost host;
  DigitalCompareModel model{service, host};
  model.set_runs("/d/spm", {"RUN_B", "RUN_A"});
  CHECK_FALSE(model.can_compare());
  CHECK(model.toggle("RUN_A"));
  CHECK_FALSE(model.compare());  // one run is not a comparison
  CHECK(model.toggle("RUN_B"));
  CHECK_FALSE(model.toggle("RUN_X"));
  CHECK(model.set_baseline("RUN_B"));
  CHECK(model.chosen() == std::vector<std::string>{"RUN_B", "RUN_A"});
  REQUIRE(model.compare());
  host.wait();
  REQUIRE(service.compared.size() == 1);
  CHECK(service.compared[0] == std::vector<std::string>{"RUN_B", "RUN_A"});
  CHECK(model.header() == std::vector<std::string>{"Metric", "★ RUN_A", "RUN_B"});
  REQUIRE(model.rows().size() == 2);
  CHECK(model.rows()[0] == std::vector<std::string>{"design__instance__count", "1200", "1140  Δ -60 (-5.00 %) better"});
  model.set_changed_only(true);
  CHECK(model.rows().size() == 1);
  CHECK(model.difference_lines() ==
        std::vector<std::string>{"◆ librelane_version: 3.0.16 → 3.0.17", "~ CLOCK_PERIOD: 10 → 12"});
  CHECK_FALSE(model.layout_enabled());
  CHECK(model.layout_note() == view.layout_notice);
  CHECK(model.toggle("RUN_A"));  // removing a run
  CHECK_FALSE(model.can_compare());
}
