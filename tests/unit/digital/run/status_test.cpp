// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Run status, cancellation, resume and re-attach
// (openspec/changes/m10-digital-flow tasks 9.4, 9.6; Q-DIGITAL-23, -26, -27, -67).
//
// Owner: RUN.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/digital/run/status.hpp"
#include "run/run_fixture.hpp"

namespace digital = hefesto::digital;
namespace run = hefesto::digital::run;
using hefesto::digital::test::RunWorld;
using hefesto::digital::test::write_file;
using std::chrono::milliseconds;

namespace {

run::RunDirSnapshot snapshot(bool final_metrics, std::uint64_t error_bytes) {
  run::RunDirSnapshot s;
  s.has_final = s.has_final_metrics = final_metrics;
  s.error_log_bytes = error_bytes;
  return s;
}

}  // namespace

TEST_CASE("Sign-off check fails", "[cap:digital-flow-run][req:Run status]") {
  CHECK(run::classify(1, snapshot(true, 40), false) == run::RunStatus::completed_with_errors);
  CHECK(run::classify(0, snapshot(true, 0), false) == run::RunStatus::succeeded);
  CHECK(run::classify(0, snapshot(false, 0), false) == run::RunStatus::failed);  // exit 0 without final/
  CHECK(run::classify(1, snapshot(true, 0), false) == run::RunStatus::failed);   // nonzero, empty error.log
  CHECK(run::classify(1, snapshot(false, 10), false) == run::RunStatus::failed);
  CHECK(run::classify(0, snapshot(true, 0), true) == run::RunStatus::cancelled);
  CHECK(run::status_name(run::RunStatus::completed_with_errors) == "completed with errors");
  CHECK(run::parse_status("completed with errors") == run::RunStatus::completed_with_errors);
}

TEST_CASE("A re-attached run's status comes from its directory", "[cap:digital-flow-run][req:Run status]") {
  // Q-DIGITAL-67: the exit status of a process that is not our child is unknown.
  CHECK(run::classify(std::nullopt, snapshot(true, 0), false) == run::RunStatus::succeeded);
  CHECK(run::classify(std::nullopt, snapshot(true, 5), false) == run::RunStatus::completed_with_errors);
  CHECK(run::classify(std::nullopt, snapshot(false, 0), false) == run::RunStatus::failed);
}

TEST_CASE("Cancel during routing", "[cap:digital-flow-run][req:Cancellation]") {
  RunWorld w;
  w.host->polls_to_exit = -1;  // ignores the interrupt and the termination request
  auto active = w.launch();
  REQUIRE(active.ok());
  write_file(w.design / "runs" / active.value().tag / "44-openroad-detailedrouting" / "state_in.json", "{}");
  auto cancelled = run::cancel_run(run::flow_runtime(), w.fs, w.clock, w.design, active.value().tag);
  REQUIRE(cancelled.ok());
  const std::vector<run::SentSignal> expected{{run::Signal::interrupt, milliseconds{0}},
                                              {run::Signal::terminate, milliseconds{10'000}},
                                              {run::Signal::kill, milliseconds{20'000}}};
  CHECK(cancelled.value().sent == expected);
  CHECK(cancelled.value().ended);
  const auto record = run::read_record(w.fs, w.design, active.value().tag);
  REQUIRE(record.ok());
  CHECK(record.value().status == "cancelled");
  CHECK(std::filesystem::exists(w.design / "runs" / active.value().tag / "44-openroad-detailedrouting"));  // kept
  CHECK_FALSE(run::flow_runtime().active_on(w.design).has_value());
}

TEST_CASE("Cancellation stops when the interrupt is honoured", "[cap:digital-flow-run][req:Cancellation]") {
  RunWorld w;
  w.host->polls_to_exit = -1;
  w.host->ends_on = [](run::Signal) { return true; };
  auto active = w.launch();
  REQUIRE(active.ok());
  auto cancelled = run::cancel_run(run::flow_runtime(), w.fs, w.clock, w.design, active.value().tag);
  REQUIRE(cancelled.ok());
  CHECK(cancelled.value().sent.size() == 1);
  CHECK(cancelled.value().exit_status == 130);
  CHECK(run::cancel_run(run::flow_runtime(), w.fs, w.clock, w.design, active.value().tag).error().code ==
        "CMD-USAGE-001");  // nothing left to cancel
}

TEST_CASE("Resume a cancelled run", "[cap:digital-flow-run][req:Resuming a run]") {
  RunWorld w;
  w.host->polls_to_exit = -1;
  auto first = w.launch();
  REQUIRE(first.ok());
  REQUIRE(run::cancel_run(run::flow_runtime(), w.fs, w.clock, w.design, first.value().tag).ok());
  const auto runs_before = std::distance(std::filesystem::directory_iterator(w.design / "runs"), {});
  w.host->polls_to_exit = 1;
  run::LaunchOptions resume;
  resume.resume = true;
  resume.tag = first.value().tag;
  resume.steps.from = "OpenROAD.DetailedRouting";
  auto again = w.launch(resume);
  REQUIRE(again.ok());
  const std::vector<std::string>& argv = w.host->starts.back().argv;
  const auto tag = std::find(argv.begin(), argv.end(), "--run-tag");
  REQUIRE(tag != argv.end());
  CHECK(*(tag + 1) == "RUN_2026-11-06_14-03-09");
  CHECK(std::find(argv.begin(), argv.end(), "--from") != argv.end());
  CHECK(std::distance(std::filesystem::directory_iterator(w.design / "runs"), {}) == runs_before);  // no new dir

  run::flow_runtime().remove_active(w.design);
  w.host->answer("3.1.0\n");  // another version: confirmation needed (DIGITAL-RUN-010)
  w.answer = false;
  auto changed = w.prepare(resume);
  REQUIRE_FALSE(changed.ok());
  CHECK(std::find(w.asked.begin(), w.asked.end(), "DIGITAL-RUN-003") != w.asked.end());
  run::LaunchOptions missing;
  missing.resume = true;
  missing.tag = "RUN_none";
  w.answer = true;
  w.host->answer("3.0.17\n");
  CHECK(w.prepare(missing).error().code == "CMD-USAGE-001");
}

TEST_CASE("Resume with another version asks first", "[cap:digital-flow-run][req:Resuming a run]") {
  RunWorld w;
  auto first = w.launch();
  REQUIRE(first.ok());
  REQUIRE(run::finish_run(run::flow_runtime(), w.fs, w.clock, w.design, first.value().tag, 1, false).ok());
  hefesto::digital::install::confirm_untested(w.settings, "ll", "3.1.0");
  w.host->answer("3.1.0\n");
  run::LaunchOptions resume;
  resume.resume = true;
  resume.tag = first.value().tag;
  w.answer = false;
  auto refused = w.prepare(resume);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "DIGITAL-RUN-010");
  CHECK(w.host->flow_starts() == 1);
}

TEST_CASE("Detached run re-attached by PID and start time", "[cap:digital-flow-run][req:Cancellation]") {
  RunWorld w;
  w.host->polls_to_exit = -1;
  auto active = w.launch();
  REQUIRE(active.ok());
  const std::string tag = active.value().tag;
  const auto process = run::read_process(w.fs, w.design, tag);
  REQUIRE(process.ok());
  CHECK(process.value().pid == active.value().handle.record.pid);
  run::flow_runtime().remove_active(w.design);  // the app restarted
  w.host->processes.clear();
  w.host->alive = process.value();  // still alive
  auto status = run::run_status(run::flow_runtime(), w.fs, w.clock, w.design, tag);
  REQUIRE(status.ok());
  CHECK(status.value().attached);
  CHECK(status.value().status == run::RunStatus::running);
  CHECK(run::active_tag(run::flow_runtime(), w.fs, w.design) == tag);

  run::ProcessRecord reused = process.value();
  reused.start_time = "another process";
  w.host->alive = reused;  // PID reused by another process: the run is shown as ended, not attached
  auto ended = run::run_status(run::flow_runtime(), w.fs, w.clock, w.design, tag);
  REQUIRE(ended.ok());
  CHECK_FALSE(ended.value().attached);
  CHECK(ended.value().status == run::RunStatus::failed);  // no final/metrics.json
  CHECK(run::read_record(w.fs, w.design, tag).value().status == "failed");
  CHECK_FALSE(run::active_tag(run::flow_runtime(), w.fs, w.design).has_value());
}

TEST_CASE("Watching a run until it ends", "[cap:digital-flow-run][req:Progress reporting]") {
  RunWorld w;
  w.host->polls_to_exit = 4;
  w.host->on_start = [](const run::FlowLaunch& l) {
    if (l.argv.back().ends_with("config.yaml")) {
      const auto dir = l.working_directory / "runs" / l.argv[l.argv.size() - 2];
      write_file(dir / "01-verilator-lint" / "state_out.json", "{\"metrics\": {}}");
      write_file(dir / "final" / "metrics.json", "{}");
    } else {
      write_file(l.stdout_path, "3.0.17\n");
    }
  };
  auto active = w.launch();
  REQUIRE(active.ok());
  int updates = 0;
  auto ended = run::watch_until_end(run::flow_runtime(), w.fs, w.clock, active.value(),
                                    [&](const run::WatchUpdate&) { ++updates; });
  REQUIRE(ended.ok());
  CHECK(ended.value().status == "succeeded");
  CHECK(ended.value().exit_status == 0);
  CHECK(updates >= 2);
  CHECK_FALSE(ended.value().ended.empty());
}
