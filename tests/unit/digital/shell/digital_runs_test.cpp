// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Runs window's Summary and Metrics tabs (openspec/changes/
// m10-digital-flow task 13.2) over a fake RESULTS service.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "fake_flow_service.hpp"
#include "hefesto/shell/digital_runs_model.hpp"

namespace sd = hefesto::shell::digital;
using sd::test::FakeFlowResultsService;

#define SUMMARY_REQ "[cap:digital-flow-results][req:Run summary]"
#define METRICS_REQ "[cap:digital-flow-results][req:Metrics model]"
#define GATES_REQ "[cap:digital-flow-results][req:Metric evaluation]"

namespace {

void results(FakeFlowResultsService& s) {
  s.run_rows = {sd::RunRow{"RUN_2026-11-07_09-00-00", sd::RunState::completed_with_errors, "2026-11-07 09:00",
                           "1 h 12 min", "3.0.17", "sky130A", "lvs fix", true},
                sd::RunRow{"RUN_2026-11-06_14-03-09", sd::RunState::succeeded, "2026-11-06 14:03", "58 min", "3.0.17",
                           "sky130A", "", false}};
  sd::RunSummary sum;
  sum.run = s.run_rows[0];
  sum.design = "spm";
  sum.config_file = "/w/spm/config.yaml";
  sum.argv = {"/opt/ll/bin/librelane", "--run-tag", "RUN_2026-11-07_09-00-00", "/w/spm/config.yaml"};
  sum.final_dir = "/w/spm/runs/RUN_2026-11-07_09-00-00/final";
  sum.gates = {sd::GateRow{"DRC errors (Magic)", "magic__drc_error__count", "0", "= 0", sd::GateResult::pass},
               sd::GateRow{"LVS errors", "design__lvs_error__count", "2", "= 0", sd::GateResult::fail},
               sd::GateRow{"Antenna violations", "route__antenna_violation__count", "", "= 0", sd::GateResult::missing}};
  s.summaries[sum.run.tag] = sum;
  s.metric_sets[sum.run.tag] = {
      sd::MetricValue{"design__instance__count", "design__instance__count", {}, "1214"},
      sd::MetricValue{"timing__setup__ws__corner:nom_tt_025C_1v80", "timing__setup__ws", {{"corner", "nom_tt_025C_1v80"}},
                      "3.2049999"},
      sd::MetricValue{"design__die__area", "design__die__area", {}, "2.5E+4"}};
}

}  // namespace

TEST_CASE("run list: newest first with status chip, facts, label and keep mark", SUMMARY_REQ) {
  FakeFlowResultsService s;
  results(s);
  sd::DigitalJobHost host;
  sd::DigitalRunsModel m(s, host);
  m.open("/w/spm");
  const auto rows = m.runs();
  REQUIRE(rows.size() == 2);
  CHECK(rows[0].status == "▲ completed with errors");
  CHECK(rows[0].label == "★ lvs fix");
  CHECK(rows[1].status == "● succeeded");
  CHECK_FALSE(m.select("RUN_nope"));
}

TEST_CASE("selecting a run loads its summary off the UI thread; the sign-off table never passes a missing metric",
          GATES_REQ) {
  FakeFlowResultsService s;
  results(s);
  sd::DigitalJobHost host;
  sd::DigitalRunsModel m(s, host);
  m.open("/w/spm");
  REQUIRE(m.select("RUN_2026-11-07_09-00-00"));
  CHECK(m.loading());
  host.wait();
  CHECK_FALSE(m.loading());
  const auto lines = m.summary_lines();
  REQUIRE(lines.size() == 6);
  CHECK(lines[0] == "▲ completed with errors · RUN_2026-11-07_09-00-00");
  CHECK(lines[4] == "Final views: /w/spm/runs/RUN_2026-11-07_09-00-00/final");
  CHECK(lines[5] == "Command: /opt/ll/bin/librelane --run-tag RUN_2026-11-07_09-00-00 /w/spm/config.yaml");
  const auto table = m.signoff();
  REQUIRE(table.size() == 3);
  CHECK(table[0].result == "● pass");
  CHECK(table[1].result == "■ fail");
  CHECK(table[2].result == "◆ missing");
  CHECK(table[2].value == "–");
  CHECK(m.signoff_line() == "Sign-off: 1 pass · 1 fail · 1 missing");
}

TEST_CASE("a run without final views says so", SUMMARY_REQ) {
  FakeFlowResultsService s;
  results(s);
  s.summaries["RUN_2026-11-07_09-00-00"].final_dir.clear();
  sd::DigitalJobHost host;
  sd::DigitalRunsModel m(s, host);
  m.open("/w/spm");
  REQUIRE(m.select("RUN_2026-11-07_09-00-00"));
  host.wait();
  CHECK(m.summary_lines()[4].rfind("▲ The flow did not reach its end", 0) == 0);
}

TEST_CASE("metrics: grouped, modifiers as dimensions, values as their source text, filtered", METRICS_REQ) {
  FakeFlowResultsService s;
  results(s);
  sd::DigitalJobHost host;
  sd::DigitalRunsModel m(s, host);
  m.open("/w/spm");
  REQUIRE(m.select("RUN_2026-11-07_09-00-00"));
  host.wait();
  CHECK(m.metric_groups() == std::vector<std::string>{"design", "timing"});
  const auto rows = m.metric_rows();
  REQUIRE(rows.size() == 3);
  CHECK(rows[0].group == "design");
  CHECK(rows[1].group == "design");  // grouped before timing
  CHECK(rows[1].value == "2.5E+4");  // never rounded or reformatted
  CHECK(rows[2].name == "timing__setup__ws");
  CHECK(rows[2].dimensions == "corner:nom_tt_025C_1v80");
  CHECK(rows[2].value == "3.2049999");
  m.set_metric_filter("SETUP");
  REQUIRE(m.metric_rows().size() == 1);
  CHECK(sd::metric_group("route__wirelength") == "route");
}

TEST_CASE("a second selection during a load supersedes it", SUMMARY_REQ) {
  FakeFlowResultsService s;
  results(s);
  sd::DigitalJobHost host;
  sd::DigitalRunsModel m(s, host);
  m.open("/w/spm");
  REQUIRE(m.select("RUN_2026-11-06_14-03-09"));
  REQUIRE(m.select("RUN_2026-11-07_09-00-00"));
  host.wait();  // the first load ends (cancelled), the queued one starts
  host.wait();
  CHECK_FALSE(m.loading());
  REQUIRE_FALSE(m.summary_lines().empty());
  CHECK(m.summary_lines()[0].find("RUN_2026-11-07_09-00-00") != std::string::npos);
}
