// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// read_results, the run summary, the metrics model and the gates (tasks.md
// 11.1, 11.2, 11.4, 11.8; digital-flow-results "Run summary", "Metrics
// model", "Metric evaluation", "Opening the final layout", "Untrusted
// results and platform availability"; golden DF-RES-01..03, -05, -13,
// -14). The spm run is a copy of the captured LibreLane 3.0.17 fixture
// (data/results/NOTICE.txt): it has no hefesto-run.json, like a run started
// with `librelane config.yaml`. Native: no magic-compat branch (design D5).
// Owner: RESULTS.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <optional>
#include <string>

#include "block/block_fixture.hpp"
#include "digital_fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/results/layout.hpp"
#include "hefesto/digital/results/summary.hpp"
#include "hefesto/pcell/framework/tcl_list.hpp"

namespace results = hefesto::digital::results;
namespace codes = hefesto::digital::codes;
namespace test = hefesto::digital::test;
namespace fs = std::filesystem;
using hefesto::digital::HostPlatform;
using results::GateState;

namespace {

fs::path spm_run() {
  return test::data("results/spm_run/runs/fixture");
}

/// A copy of the spm run in a scratch design folder (`<scratch>/spm/runs/<tag>`).
fs::path copy_run(const test::Scratch& scratch, std::string_view tag = "fixture") {
  const fs::path to = scratch.dir / "spm" / "runs" / std::string{tag};
  fs::create_directories(to.parent_path());
  fs::copy(spm_run(), to, fs::copy_options::recursive);
  return to;
}

results::RunResults read(const fs::path& dir) {
  hefesto::platform::LocalFileSystem files;
  auto run = results::read_results(files, dir);
  REQUIRE(run.ok());
  return std::move(run).value();
}

const results::GateRow& gate(const results::GateTable& t, std::string_view metric) {
  for (const auto& r : t.rows) {
    if (r.gate.metric == metric) {
      return r;
    }
  }
  FAIL("no gate " << metric);
  return t.rows.front();
}

results::Metrics metrics(std::string_view json) {
  return results::read_metrics_json(json);
}

}  // namespace

TEST_CASE("Run started from the command line", "[cap:digital-flow-results][req:Run summary]") {
  test::Scratch scratch;
  const fs::path dir = copy_run(scratch);
  // A run directory without hefesto-run.json and whose resolved.json carries no LibreLane version.
  std::string resolved = test::read_file(dir / "resolved.json");
  const auto at = resolved.find("\"librelane_version\": \"3.0.17\"");
  REQUIRE(at != std::string::npos);
  resolved.replace(at, std::string_view{"\"librelane_version\": \"3.0.17\""}.size(), "\"librelane_version\": null");
  test::write_file(dir / "resolved.json", resolved);
  const auto run = read(dir);
  CHECK_FALSE(run.summary.has_record);
  CHECK(run.summary.tag == "fixture");
  CHECK(run.summary.design == "spm");
  CHECK(run.summary.librelane_version == "unknown");
  CHECK(run.summary.status == "succeeded");  // Q-DIGITAL-73: decided from the folder
  CHECK(run.summary.pdk == "sky130A");
  CHECK(run.summary.scl == "sky130_fd_sc_hd");
  CHECK(run.summary.has_final);
  CHECK(run.metrics_source == "final/metrics.json");
  CHECK(run.steps.size() == 5);
}

TEST_CASE("The LibreLane version of a run without hefesto-run.json comes from resolved.json (DF-RES-01, Q-DIGITAL-77)",
          "[cap:digital-flow-results][req:Run summary]") {
  const auto run = read(spm_run());
  CHECK(run.summary.librelane_version == "3.0.17");
  CHECK(run.summary.version_source == "resolved.json");
  CHECK(run.summary.warning_lines == 32);
  CHECK(run.summary.error_lines == 0);
  CHECK(run.summary.duration == "0:00:00.000");  // the sum of the (pruned) step runtimes
  REQUIRE(run.steps.size() == 5);
  CHECK(run.steps[0].dir == "01-verilator-lint");
  CHECK(run.steps[0].status == results::StepStatus::finished);
  CHECK(run.steps[0].runtime == "0:00:00.000");
  CHECK(run.steps[4].ordinal == 76);
  CHECK(run.reports.size() == 4);  // antenna.rpt, drc.magic.lyrdb, drc.magic.rpt, lvs.netgen.json
  CHECK(run.diagnostics.empty());
}

TEST_CASE("Sign-off table of the captured spm run (DF-RES-14)", "[cap:digital-flow-results][req:Metric evaluation]") {
  const auto run = read(spm_run());
  REQUIRE(run.gates.rows.size() == 15);
  CHECK(run.gates.count(GateState::pass) == 15);
  CHECK(gate(run.gates, "timing__setup__ws").value == "3.590931209580248");
  CHECK(gate(run.gates, "timing__hold__ws").value == "0.2531265546592231");
  CHECK(gate(run.gates, "magic__drc_error__count").value == "0");
  CHECK(run.metrics.items.size() == 301);
}

TEST_CASE("A run with hefesto-run.json is summarized from the record",
          "[cap:digital-flow-results][req:Run summary]") {
  test::Scratch scratch;
  const fs::path dir = copy_run(scratch, "RUN_2026-11-06_14-03-09");
  test::write_file(dir / "hefesto-run.json", R"({
  "argv": ["librelane", "--flow", "Classic", "config.yaml"],
  "ended": "2026-11-06T14:05:10+01:00",
  "exit_status": 0,
  "hefesto_run": 1,
  "installation": {"mode": "native", "version": "3.0.17"},
  "pdk": {"scl": "sky130_fd_sc_hd", "store_commit": "abc123", "variant": "sky130A"},
  "started": "2026-11-06T14:03:09+01:00",
  "status": "succeeded"
}
)");
  test::write_file(scratch.dir / "spm" / ".hefesto" / "digital.json",
                   R"({"labels": {"RUN_2026-11-06_14-03-09": "baseline"}})");
  const auto run = read(dir);
  CHECK(run.summary.has_record);
  CHECK(run.summary.status == "succeeded");
  CHECK(run.summary.exit_status == 0);
  CHECK(run.summary.flow == "Classic");
  CHECK(run.summary.version_source == "hefesto-run.json");
  CHECK(run.summary.pdk_commit == "abc123");
  CHECK(run.summary.duration == "0:02:01.000");
  CHECK(run.summary.label == "baseline");
}

TEST_CASE("Metrics of a run without final/ come from the newest state_out.json",
          "[cap:digital-flow-results][req:Metrics model]") {
  test::Scratch scratch;
  const fs::path dir = copy_run(scratch);
  fs::remove_all(dir / "final");
  const auto run = read(dir);
  CHECK_FALSE(run.summary.has_final);
  CHECK(run.metrics_source == "76-misc-reportmanufacturability/state_out.json");
  REQUIRE(run.metrics.find("design__instance__count") != nullptr);
  CHECK(run.metrics.find("design__instance__count")->text == "1226");
  hefesto::platform::LocalFileSystem files;
  const auto history = results::metric_history(files, run, "design__instance__count");
  REQUIRE_FALSE(history.empty());
  CHECK(history.back().step == "76-misc-reportmanufacturability");
  CHECK(history.front().ordinal < history.back().ordinal);
}

TEST_CASE("Malformed run files are isolated (DF-RES-13)",
          "[cap:digital-flow-results][req:Untrusted results and platform availability]") {
  test::Scratch scratch;
  const fs::path dir = copy_run(scratch);
  test::write_file(dir / "resolved.json", "{ not json");
  test::write_file(dir / "final" / "metrics.json", R"({"a__b": 1, "c__d": tru)");
  const auto run = read(dir);
  CHECK(run.summary.design == "unknown");
  REQUIRE(run.metrics.items.size() == 1);  // what was read before the error
  int malformed = 0;
  for (const auto& d : run.diagnostics) {
    malformed += d.code == codes::kMalformedReport ? 1 : 0;
  }
  CHECK(malformed == 2);
  CHECK(run.steps.size() == 5);  // the rest of the run is still shown
}

TEST_CASE("Results on iPad", "[cap:digital-flow-results][req:Untrusted results and platform availability]") {
  const auto ipad = results::run_actions(HostPlatform::ipados);
  CHECK(ipad.browse);
  CHECK(ipad.open_reports);
  CHECK(ipad.map_to_layout);
  CHECK(ipad.open_final_layout);
  CHECK_FALSE(ipad.rerun);
  CHECK_FALSE(ipad.remove);
  CHECK_FALSE(ipad.import_block);
  const auto desktop = results::run_actions(HostPlatform::desktop);
  CHECK((desktop.rerun && desktop.remove && desktop.import_block));
  // Reading a run's reports is the same code on both platforms.
  CHECK(read(spm_run()).reports.size() == 4);
}

TEST_CASE("Corner-qualified metric", "[cap:digital-flow-results][req:Metrics model]") {
  const auto m = metrics(R"({"timing__setup__ws": 2.1, "timing__setup__ws__corner:nom_tt_025C_1v80": 3.4,
                             "timing__setup__ws__corner:max_ss_100C_1v60": 2.1})");
  const auto groups = results::group_metrics(m);
  REQUIRE(groups.size() == 1);
  CHECK(groups[0].category == "timing");
  REQUIRE(groups[0].rows.size() == 1);
  const auto& row = groups[0].rows[0];
  CHECK(row.base == "setup__ws");
  CHECK(row.aggregate == "2.1");
  CHECK(row.columns == std::vector<std::pair<std::string, std::string>>{{"nom_tt_025C_1v80", "3.4"},
                                                                       {"max_ss_100C_1v60", "2.1"}});
}

TEST_CASE("Metric names, source-text precision and the other category (DF-RES-02)",
          "[cap:digital-flow-results][req:Metrics model]") {
  const auto name = results::parse_metric_name("timing__hold__ws__corner:nom_tt_025C_1v80");
  CHECK(name.category == "timing");
  CHECK(name.base == "hold__ws");
  CHECK(name.dimensions == std::vector<std::pair<std::string, std::string>>{{"corner", "nom_tt_025C_1v80"}});
  CHECK(results::parse_metric_name("flat").other);
  CHECK(results::parse_metric_name("a____b").other);
  const auto m = metrics(R"({"power__total": 0.0014847362181171775, "x": 1.50, "s__t": "Infinity", "n__u": null,
                             "timing__setup_r2r__ws": Infinity, "y__z": -Infinity, "w__v": NaN, "after__it": 2})");
  CHECK(m.find("power__total")->text == "0.0014847362181171775");
  CHECK(m.find("x")->text == "1.50");  // no rounding
  CHECK(m.find("s__t")->text == "Infinity");
  CHECK_FALSE(m.find("s__t")->number);
  // LibreLane writes Python's non-JSON constants (Q-DIGITAL-80): numbers without a value, text kept.
  REQUIRE(m.find("timing__setup_r2r__ws") != nullptr);
  CHECK(m.find("timing__setup_r2r__ws")->text == "Infinity");
  CHECK(m.find("timing__setup_r2r__ws")->kind == results::MetricKind::number);
  CHECK_FALSE(m.find("timing__setup_r2r__ws")->number);
  CHECK(m.find("y__z")->text == "-Infinity");
  CHECK(m.find("after__it")->text == "2");
  CHECK(m.diagnostics.empty());
  const auto groups = results::group_metrics(m);
  CHECK(groups.back().category == "other");
  CHECK(groups.back().rows[0].base == "x");
}

TEST_CASE("Hold violation fails the gate", "[cap:digital-flow-results][req:Metric evaluation]") {
  const auto table =
      results::evaluate_gates(metrics(R"({"timing__hold__ws": -0.05, "timing__hold_vio__count": 3})"),
                              results::default_gates());
  CHECK(gate(table, "timing__hold__ws").state == GateState::fail);
  CHECK(gate(table, "timing__hold_vio__count").state == GateState::fail);
  CHECK(gate(table, "timing__hold__ws").value == "-0.05");
}

TEST_CASE("Missing metric", "[cap:digital-flow-results][req:Metric evaluation]") {
  const auto table = results::evaluate_gates(metrics(R"({"magic__drc_error__count": 0})"), results::default_gates());
  CHECK(gate(table, "klayout__drc_error__count").state == GateState::not_available);
  CHECK(gate(table, "magic__drc_error__count").state == GateState::pass);
  CHECK(results::gate_state_name(GateState::not_available) == "not available");
}

TEST_CASE("Per-design gates from digital.json replace the defaults (DF-RES-03, Q-DIGITAL-79)",
          "[cap:digital-flow-results][req:Metric evaluation]") {
  const auto set = results::parse_design_gates(R"({"gates": [
    {"metric": "timing__setup__ws", "fails_when": "<", "threshold": 0.5},
    {"metric": "design__instance__count", "fails_when": ">", "threshold": 1000},
    {"metric": "broken"}]})");
  CHECK(set.from_design);
  REQUIRE(set.gates.size() == 2);
  REQUIRE(set.warnings.size() == 1);
  CHECK(set.warnings[0].severity == hefesto::diag::Severity::warning);
  const auto table =
      results::evaluate_gates(metrics(R"({"timing__setup__ws": 0.4, "design__instance__count": 1226})"), set);
  CHECK(table.count(GateState::fail) == 2);
  CHECK(results::parse_design_gates(R"({"labels": {}})").gates.size() == 15);
  const auto bad = results::parse_design_gates("not json");
  CHECK(bad.gates.size() == 15);
  CHECK(bad.warnings.size() == 1);
  CHECK(results::metric_direction("timing__setup__ws__corner:x") == 1);
  CHECK(results::metric_direction("design__instance__area") == -1);
  CHECK(results::metric_direction("power__total") == 0);
}

TEST_CASE("Metrics limits", "[cap:digital-flow-results][req:Results input limits]") {
  results::ResultLimits limits;
  limits.metrics = 2;
  const auto m = results::read_metrics_json(R"({"a__b": 1, "a__c": 2, "a__d": 3})", limits);
  CHECK(m.items.size() == 2);
  CHECK(m.truncated);
  CHECK(m.diagnostics.at(0).code == codes::kResultLimit);
  CHECK(results::ResultLimits{}.metrics == 1'000'000);
  CHECK(results::ResultLimits{}.metrics_bytes == 64ULL << 20U);
  std::string deep(200, '[');
  const auto d = results::read_metrics_json("{\"a\": " + deep + "}");
  CHECK(d.items.empty());
  CHECK(d.diagnostics.at(0).code == codes::kMalformedReport);
}

TEST_CASE("Step directories and runtimes", "[cap:digital-flow-results][req:Log viewer]") {
  CHECK(results::parse_step_dir("39-openroad-globalrouting") == std::pair<std::size_t, std::string>{39, "openroad-globalrouting"});
  CHECK_FALSE(results::parse_step_dir("final"));
  CHECK_FALSE(results::parse_step_dir("hefesto-run.json"));
  CHECK(results::parse_runtime("0:01:02.5") == 62'500);
  CHECK(results::parse_runtime("12:00:00.000") == 43'200'000);
  CHECK_FALSE(results::parse_runtime("1:2:3"));
  CHECK(results::format_runtime(62'500) == "0:01:02.500");
  // Regression: 9-digit hours let 10,000 crafted runtime.txt files overflow the summed duration (UB).
  CHECK(results::parse_runtime("999999:59:59.999") == 3'599'999'999'999);
  CHECK_FALSE(results::parse_runtime("1000000:00:00.000"));
  CHECK_FALSE(results::parse_runtime("999999999:00:00.000"));
}

TEST_CASE("Step status from the step directory's files", "[cap:digital-flow-results][req:Run summary]") {
  // Q-DIGITAL-81: state_out.json finished; state_in.json or config.json started; otherwise skipped.
  test::Scratch scratch;
  const fs::path dir = scratch.dir / "d" / "runs" / "RUN_1";
  test::write_file(dir / "01-a" / "state_in.json", "{}");
  test::write_file(dir / "01-a" / "runtime.txt", "0:00:01.000\n");
  test::write_file(dir / "02-b" / "config.json", "{}");
  test::write_file(dir / "03-c" / "c.log", "");
  test::write_file(dir / "04-d" / "state_out.json", "{\"metrics\": {}}");
  test::write_file(dir / "04-d" / "runtime.txt", "0:00:02.500\n");
  const auto run = read(dir);
  REQUIRE(run.steps.size() == 4);
  CHECK(run.steps[0].status == results::StepStatus::started);
  CHECK(run.steps[1].status == results::StepStatus::started);
  CHECK(run.steps[2].status == results::StepStatus::skipped);
  CHECK(run.steps[3].status == results::StepStatus::finished);
  CHECK(run.summary.duration == "0:00:03.500");  // no start and end time: the sum of the step runtimes
}

TEST_CASE("The detailed-routing .drc in the step directory is listed",
          "[cap:digital-flow-results][req:OpenROAD routing DRC report]") {
  // Regression: LibreLane 3.0.17 writes 44-openroad-detailedrouting/spm.drc beside the step's
  // state files, not under reports/; only reports/ was searched, so the routing DRC was never offered.
  test::Scratch scratch;
  const fs::path dir = scratch.dir / "spm" / "runs" / "RUN_1";
  test::write_file(dir / "44-openroad-detailedrouting" / "state_out.json", "{}");
  test::write_file(dir / "44-openroad-detailedrouting" / "spm.drc",
                   "violation type: Short\n  srcs: net12 net40\n  bbox = (5.1, 7.2) - (5.3, 7.4) on Layer met2\n");
  const auto run = read(dir);
  REQUIRE(run.reports.size() == 1);
  CHECK(run.reports[0].kind == hefesto::digital::reports::ReportKind::openroad_drc);
  CHECK(run.reports[0].step == "44-openroad-detailedrouting");
  CHECK(run.reports[0].path.filename() == "spm.drc");
}

TEST_CASE("Open final layout", "[cap:digital-flow-results][req:Opening the final layout]") {
  test::Scratch scratch;
  const fs::path dir = scratch.dir / "spm" / "runs" / "RUN_1";
  test::write_file(dir / "resolved.json", R"({"DESIGN_NAME": "spm"})");
  test::write_file(dir / "final" / "gds" / "spm.gds", test::read_file(test::data("spm_final/gds/spm.gds")));
  test::write_file(dir / "final" / "gds" / "other.gds", "not read");
  test::write_file(dir / "final" / "def" / "spm.def", "VERSION 5.8 ;\n");
  test::write_file(dir / "final" / "lef" / "spm.lef", "VERSION 5.7 ;\n");
  const auto run = read(dir);
  hefesto::platform::LocalFileSystem files;
  const auto choice = results::choose_final_layout(files, run);
  REQUIRE(choice.gds);
  CHECK(choice.gds->filename() == "spm.gds");  // several files: the one named after the design
  CHECK(choice.def->filename() == "spm.def");
  CHECK(choice.can_import_block);
  for (const bool compat : {true, false}) {
    test::BlockSession s{compat};
    const auto top = results::open_final_layout(s.session.editor, files, run);
    REQUIRE(top.ok());
    CHECK(top.value() == "spm");
    const auto* cell = s.session.editor.cells.find("spm");
    REQUIRE(cell != nullptr);
    CHECK(cell->flags().no_edit);  // read-only, closed without saving
  }
}

TEST_CASE("the final layouts of two runs are compared by diff",
          "[cap:digital-flow-results][req:Comparing runs][cap:hefesto-collaboration-and-diff]") {
  test::Scratch scratch;
  hefesto::platform::LocalFileSystem files;
  const auto run = [&](const std::string& tag, const std::string& metal) {
    const fs::path dir = scratch.dir / "a b" / "runs" / tag;  // the path is one word of the command
    test::write_file(dir / "resolved.json", R"({"DESIGN_NAME": "spm"})");
    if (!metal.empty()) {
      test::write_file(dir / "final" / "mag" / "spm.mag",
                       "magic\ntech blocktech\ntimestamp 1\n<< metal1 >>\nrect " + metal + "\n<< end >>\n");
      test::write_file(dir / "final" / "mag" / "other.mag", "not read");
    }
    return read(dir);
  };
  const auto baseline = run("RUN_1", "0 0 10 10");
  const auto other = run("RUN_2", "0 0 10 12");
  const auto plan = results::plan_layout_comparison(files, baseline, other);
  CHECK(plan.notice.empty());
  for (const bool compat : {true, false}) {
    test::BlockSession s{compat};
    // Split as the Tcl console does; the plain command line has no braces.
    auto words = hefesto::pcell::split_tcl_list(plan.command);
    REQUIRE(words.ok());
    REQUIRE(words.value().size() == 5);
    const auto r = s.session.dispatcher->execute(hefesto::cmd::Invocation{
        words.value()[0], {words.value().begin() + 1, words.value().end()}, hefesto::cmd::Origin::gui, std::nullopt});
    INFO((r.diagnostics.empty() ? std::string{} : r.diagnostics.back().code + ": " + r.diagnostics.back().text));
    REQUIRE(r.ok());
    std::string text;
    for (const auto& d : r.diagnostics) {
      text += d.code == "COLLAB-DIFF-003" ? d.text : std::string{};
    }
    CHECK(text == "spm: paint added metal1 0 10 10 12");
    // The layouts are compared as files: nothing is loaded into the session.
    CHECK(s.session.editor.cells.find("spm") == nullptr);
  }
  const auto missing = results::plan_layout_comparison(files, baseline, run("RUN_3", ""));
  CHECK(missing.command.empty());
  CHECK(missing.notice.find("RUN_3") != std::string::npos);
}

TEST_CASE("No final layout to open (DF-RES-05)", "[cap:digital-flow-results][req:Opening the final layout]") {
  test::Scratch scratch;
  const fs::path dir = scratch.dir / "d" / "runs" / "RUN_2";
  test::write_file(dir / "flow.log", "Starting\n");
  const auto run = read(dir);
  test::BlockSession s;
  hefesto::platform::LocalFileSystem files;
  const auto top = results::open_final_layout(s.session.editor, files, run);
  REQUIRE_FALSE(top.ok());
  CHECK(top.error().code == codes::kMalformedReport);
}

TEST_CASE("Non-finite metric value", "[cap:digital-flow-results][req:Metrics model]") {
  // Q-DIGITAL-80: NaN and Infinity are numbers without a value; the rest of the file is read.
  const auto m = metrics(R"({"timing__setup__ws": NaN, "power__total": Infinity, "design__instance__count": 3})");
  CHECK(m.diagnostics.empty());
  REQUIRE(m.find("timing__setup__ws") != nullptr);
  CHECK(m.find("timing__setup__ws")->text == "NaN");
  CHECK(m.find("power__total")->text == "Infinity");
  CHECK(m.find("design__instance__count")->number == 3.0);
  const auto table = results::evaluate_gates(m, results::default_gates());
  CHECK(gate(table, "timing__setup__ws").state == GateState::not_available);
}

TEST_CASE("Per-design gate", "[cap:digital-flow-results][req:Metric evaluation]") {
  // Q-DIGITAL-79: the `gates` member of digital.json replaces the default table.
  const auto set = results::parse_design_gates(
      R"({"gates": [{"metric": "timing__setup__ws", "fails_when": "<", "threshold": 0.5}]})");
  REQUIRE(set.gates.size() == 1);
  CHECK(set.warnings.empty());
  const auto table = results::evaluate_gates(metrics(R"({"timing__setup__ws": 0.3})"), set);
  REQUIRE(table.rows.size() == 1);
  CHECK(table.rows[0].state == GateState::fail);
  CHECK(table.rows[0].value == "0.3");
  // A `gates` member that is not an array: the default table, with a warning.
  const auto bad = results::parse_design_gates(R"({"gates": {"metric": "x"}})");
  CHECK(bad.gates.size() == 15);
  CHECK_FALSE(bad.from_design);
  REQUIRE(bad.warnings.size() == 1);
  CHECK(bad.warnings[0].code == codes::kMalformedReport);
}

TEST_CASE("Per-design gate entries that are not objects", "[cap:digital-flow-results][req:Metric evaluation]") {
  // Q-DIGITAL-79: every bad entry, of any JSON kind, is skipped with a warning.
  const auto one = results::parse_design_gates(R"({"gates": [1]})");
  CHECK(one.from_design);
  CHECK(one.gates.empty());
  REQUIRE(one.warnings.size() == 1);
  CHECK(one.warnings[0].code == codes::kMalformedReport);
  CHECK(one.warnings[0].text.find("gate 1 ") != std::string::npos);
  const auto mixed = results::parse_design_gates(
      R"({"gates": [5, {"metric": "a__b", "fails_when": ">", "threshold": 1}, "x", null, [{"metric": "c"}]]})");
  REQUIRE(mixed.gates.size() == 1);
  CHECK(mixed.gates[0].metric == "a__b");
  REQUIRE(mixed.warnings.size() == 4);
  CHECK(mixed.warnings[0].text.find("gate 1 ") != std::string::npos);
  CHECK(mixed.warnings[1].text.find("gate 3 ") != std::string::npos);
  CHECK(mixed.warnings[3].text.find("gate 5 ") != std::string::npos);
  CHECK(results::parse_design_gates(R"({"gates": []})").warnings.empty());
}

TEST_CASE("Per-design gate count limit", "[cap:digital-flow-results][req:Results input limits]") {
  // Q-DIGITAL-85: at most 10,000 gates; the first ones are kept with DIGITAL-RESULT-018.
  CHECK(results::ResultLimits{}.gates == 10'000);
  results::ResultLimits limits;
  limits.gates = 2;
  const auto set = results::parse_design_gates(R"({"gates": [
    {"metric": "a__b", "fails_when": ">", "threshold": 0},
    {"metric": "c__d", "fails_when": ">", "threshold": 0},
    {"metric": "e__f", "fails_when": ">", "threshold": 0}]})",
                                               limits);
  REQUIRE(set.gates.size() == 2);
  CHECK(set.gates[1].metric == "c__d");
  REQUIRE(set.warnings.size() == 1);
  CHECK(set.warnings[0].code == "DIGITAL-RESULT-018");
  // Many gates against many metrics: one index lookup per gate.
  results::Metrics many;
  results::GateSet gates;
  for (std::size_t i = 0; i < 100'000; ++i) {
    many.items.push_back(results::Metric{"m__n" + std::to_string(i), results::MetricKind::number, "0", 0.0});
    gates.gates.push_back(results::Gate{"m__n" + std::to_string(99'999 - i), results::GateOp::greater, 0.0, "0"});
  }
  CHECK(results::evaluate_gates(many, gates).count(GateState::pass) == 100'000);
}

TEST_CASE("Status of a run started outside Hefesto", "[cap:digital-flow-results][req:Run summary]") {
  // Q-DIGITAL-73, -67: without hefesto-run.json the folder decides once the
  // summary is read: final/metrics.json with an empty error.log is succeeded,
  // with errors completed with errors, without final/metrics.json failed.
  test::Scratch scratch;
  const fs::path dir = copy_run(scratch);
  CHECK(read(dir).summary.status == "succeeded");
  test::write_file(dir / "error.log", "[ERROR] something\n");
  CHECK(read(dir).summary.status == "completed with errors");
  fs::remove(dir / "final" / "metrics.json");
  CHECK(read(dir).summary.status == "failed");
}

TEST_CASE("LibreLane version from resolved.json", "[cap:digital-flow-results][req:Run summary]") {
  // Q-DIGITAL-77, -81: no hefesto-run.json; the version from resolved.json, steps from their files.
  const auto run = read(spm_run());
  CHECK(run.summary.librelane_version == "3.0.17");
  CHECK(run.summary.version_source == "resolved.json");
  CHECK(run.summary.started == "unknown");
  CHECK(run.summary.duration == "0:00:00.000");
  for (const auto& step : run.steps) {
    CHECK(step.status == results::StepStatus::finished);  // each pruned step keeps its state_out.json
  }
}
