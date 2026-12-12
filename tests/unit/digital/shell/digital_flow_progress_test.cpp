// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run watcher host and the progress view (openspec/changes/
// m10-digital-flow task 10.4) against a fake RUN service and an injected
// clock: no test sleeps to time the cancel escalation.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "fake_flow_service.hpp"
#include "hefesto/shell/digital_flow_progress_model.hpp"

namespace sd = hefesto::shell::digital;
using sd::test::FakeFlowRunService;
using namespace std::chrono_literals;

#define PROGRESS_REQ "[cap:digital-flow-run][req:Progress reporting]"
#define STATUS_REQ "[cap:digital-flow-run][req:Run status]"
#define CANCEL_REQ "[cap:digital-flow-run][req:Cancellation]"

namespace {

struct FakeClock {
  std::chrono::steady_clock::time_point now{};
  sd::DigitalFlowProgressModel::Clock fn() {
    return [this] { return now; };
  }
};

sd::RunSnapshot routing(std::size_t finished = 20, std::size_t total = 80) {
  sd::RunSnapshot s;
  s.step_id = "OpenROAD.GlobalRouting";
  s.step_ordinal = 39;
  s.finished = finished;
  s.total = total;
  s.step_elapsed_s = 125;
  s.log_tail = {"[INFO] Running global routing", "[INFO GRT-0001] Iteration 1"};
  s.warnings = 12;
  s.errors = 0;
  s.metrics = {{"design__instance__count", "1214"}};
  return s;
}

sd::RunSnapshot ended(sd::RunState state, int status) {
  sd::RunSnapshot s = routing();
  s.state = state;
  s.exit_status = status;
  return s;
}

const sd::RunHandle kRun{"/w/spm", "RUN_2026-11-06_14-03-09"};

}  // namespace

TEST_CASE("Progress fraction: 24 of 80 is 30 %, with the step line, counts and metrics", PROGRESS_REQ) {
  FakeFlowRunService s;
  sd::DigitalFlowWatcher watcher(1ms);
  FakeClock clock;
  sd::DigitalFlowProgressModel m(s, watcher, clock.fn());
  m.attach(kRun);
  watcher.stop();  // the test feeds snapshots itself
  CHECK(m.step_line() == "Starting RUN_2026-11-06_14-03-09…");
  m.apply(routing(24, 80));
  CHECK(m.active());
  REQUIRE(m.fraction().has_value());
  CHECK(*m.fraction() == 0.30);
  CHECK(m.fraction_text() == "30 %");
  CHECK(m.step_line() == "Step 39 of 80 · OpenROAD.GlobalRouting · 2 min 05 s");
  CHECK(m.counts_line() == "▲ 12 warnings · ■ 0 errors");
  CHECK(m.log_tail().back() == "[INFO GRT-0001] Iteration 1");
  CHECK(m.metrics().front().second == "1214");
}

TEST_CASE("no bundled step list: progress is indeterminate", PROGRESS_REQ) {
  FakeFlowRunService s;
  sd::DigitalFlowWatcher watcher(1ms);
  sd::DigitalFlowProgressModel m(s, watcher);
  m.attach(kRun);
  watcher.stop();
  m.apply(routing(20, 0));
  CHECK_FALSE(m.fraction().has_value());
  CHECK(m.fraction_text() == "step 39");
  CHECK(m.step_line() == "Step 39 · OpenROAD.GlobalRouting · 2 min 05 s");
}

TEST_CASE("the watcher polls on a worker and the UI thread takes the newest snapshot", PROGRESS_REQ) {
  FakeFlowRunService s;
  s.script = {routing(10), routing(11), ended(sd::RunState::succeeded, 0)};
  sd::DigitalFlowWatcher watcher(1ms);
  sd::DigitalFlowProgressModel m(s, watcher);
  m.attach(kRun);
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (m.state() == sd::RunState::running && std::chrono::steady_clock::now() < deadline) {
    m.pump();
    std::this_thread::sleep_for(1ms);
  }
  CHECK(m.state() == sd::RunState::succeeded);
  CHECK_FALSE(m.active());
  CHECK_FALSE(watcher.watching());  // it stops by itself after the end
  CHECK(m.status_line() == "● succeeded · exit status 0");
}

TEST_CASE("Sign-off check fails: completed with errors is shown as such", STATUS_REQ) {
  FakeFlowRunService s;
  sd::DigitalFlowWatcher watcher(1ms);
  sd::DigitalFlowProgressModel m(s, watcher);
  m.attach(kRun);
  watcher.stop();
  m.apply(routing());
  m.apply(ended(sd::RunState::completed_with_errors, 1));
  CHECK(m.status_line() == "▲ completed with errors · exit status 1");
  CHECK(s.cancelled_marks.empty());
}

TEST_CASE("Cancel during routing: interrupt, terminate 10 s later, kill 10 s after that", CANCEL_REQ) {
  FakeFlowRunService s;
  sd::DigitalFlowWatcher watcher(1ms);
  FakeClock clock;
  sd::DigitalFlowProgressModel m(s, watcher, clock.fn());
  m.attach(kRun);
  watcher.stop();
  m.apply(routing());
  REQUIRE(m.cancel());
  CHECK_FALSE(m.cancel());  // once
  REQUIRE(s.signals == std::vector<sd::RunSignal>{sd::RunSignal::interrupt});
  clock.now += 3s;
  m.pump();
  CHECK(m.cancel_line() == "Interrupt sent · terminate in 7 s");
  CHECK(s.signals.size() == 1);
  clock.now += 7s;
  m.pump();
  REQUIRE(s.signals.size() == 2);
  CHECK(s.signals[1] == sd::RunSignal::terminate);
  CHECK(m.cancel_line() == "Terminate sent · kill in 10 s");
  clock.now += 9s;
  m.pump();
  CHECK(s.signals.size() == 2);
  clock.now += 1s;
  m.pump();
  REQUIRE(s.signals.size() == 3);
  CHECK(s.signals[2] == sd::RunSignal::kill);
  CHECK(m.cancel_line() == "Kill sent to the run's process group");
  clock.now += 60s;
  m.pump();
  CHECK(s.signals.size() == 3);  // nothing after the kill
  m.apply(ended(sd::RunState::failed, -9));
  CHECK(m.state() == sd::RunState::cancelled);
  REQUIRE(s.cancelled_marks.size() == 1);
  CHECK(m.status_line().find("cancelled") != std::string::npos);
  CHECK(m.status_line().find("run folder kept") != std::string::npos);
}

TEST_CASE("a run that ends after the interrupt gets no further signal", CANCEL_REQ) {
  FakeFlowRunService s;
  sd::DigitalFlowWatcher watcher(1ms);
  FakeClock clock;
  sd::DigitalFlowProgressModel m(s, watcher, clock.fn());
  m.attach(kRun);
  watcher.stop();
  m.apply(routing());
  REQUIRE(m.cancel());
  m.apply(ended(sd::RunState::failed, 130));
  clock.now += 30s;
  m.pump();
  CHECK(s.signals.size() == 1);
  CHECK(m.state() == sd::RunState::cancelled);
}

TEST_CASE("a snapshot taken before the end does not bring an ended run back", CANCEL_REQ) {
  // CI run 47662449809 (macos-arm64-latest): the watcher's last "running" snapshot, taken before the
  // end, was applied after it, so the cancel sequence sent terminate to a run that had ended.
  FakeFlowRunService s;
  sd::DigitalFlowWatcher watcher(1ms);
  FakeClock clock;
  sd::DigitalFlowProgressModel m(s, watcher, clock.fn());
  m.attach(kRun);
  watcher.stop();
  m.apply(routing());
  REQUIRE(m.cancel());
  m.apply(ended(sd::RunState::failed, 130));
  m.apply(routing());
  clock.now += 30s;
  m.pump();
  CHECK(s.signals.size() == 1);
  CHECK(m.state() == sd::RunState::cancelled);
  CHECK_FALSE(m.active());
}

TEST_CASE("closing with an active run asks; keep running detaches and re-attaches at design open", CANCEL_REQ) {
  FakeFlowRunService s;
  sd::DigitalFlowWatcher watcher(1ms);
  FakeClock clock;
  sd::DigitalFlowProgressModel m(s, watcher, clock.fn());
  m.attach(kRun);
  watcher.stop();
  m.apply(routing());
  CHECK_FALSE(m.can_close());
  const sd::CloseDialog d = m.close_dialog();
  REQUIRE(d.buttons.size() == 3);
  CHECK(d.buttons[0].second == "Keep running");
  CHECK_FALSE(m.close(sd::CloseChoice::stay));
  CHECK(s.detached.empty());
  CHECK(m.close(sd::CloseChoice::keep_running));
  REQUIRE(s.detached.size() == 1);
  CHECK(s.signals.empty());  // the run keeps going
  CHECK(m.status_line().find("detached") != std::string::npos);
  // Next time the design opens: the live run is re-attached.
  sd::DigitalFlowWatcher watcher2(1ms);
  sd::DigitalFlowProgressModel again(s, watcher2, clock.fn());
  CHECK_FALSE(again.reattach("/w/spm"));  // no live process
  s.live = kRun;
  s.script = {routing(30)};
  REQUIRE(again.reattach("/w/spm"));
  REQUIRE(again.run().has_value());
  CHECK(again.run()->tag == kRun.tag);
  watcher2.stop();
}

TEST_CASE("closing with Cancel run cancels and closes once the run has ended", CANCEL_REQ) {
  FakeFlowRunService s;
  sd::DigitalFlowWatcher watcher(1ms);
  FakeClock clock;
  sd::DigitalFlowProgressModel m(s, watcher, clock.fn());
  m.attach(kRun);
  watcher.stop();
  m.apply(routing());
  CHECK_FALSE(m.close(sd::CloseChoice::cancel_run));
  CHECK(s.signals == std::vector<sd::RunSignal>{sd::RunSignal::interrupt});
  CHECK_FALSE(m.close_due());
  m.apply(ended(sd::RunState::failed, 130));
  CHECK(m.close_due());
  CHECK(m.can_close());
}

TEST_CASE("elapsed texts", PROGRESS_REQ) {
  CHECK(sd::elapsed_text(45) == "45 s");
  CHECK(sd::elapsed_text(125) == "2 min 05 s");
  CHECK(sd::elapsed_text(3780) == "1 h 03 min");
}
