// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The waveform viewer's commands (M9 R11, task 17.2): `sim view`, `sim
// cursor` and `sim probe -selection` act on the desktop viewer through the
// session's viewer hook; without one (headless) they keep `sim <option>:
// requires a layout or waveform window`.

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../sim/cmd/sim_fixture.hpp"
#include "hefesto/shell/waveform_commands.hpp"
#include "hefesto/shell/waveform_views.hpp"

using namespace hefesto;
using namespace hefesto::shell;
using hefesto::test::simcmd::Console;

#define INPUT_REQ "[cap:simulation-ui-and-crossprobe][req:Viewer input on every platform]"
#define HEADLESS_REQ "[cap:simulation-command][req:Headless and batch use]"
#define PERSIST_REQ "[cap:simulation-ui-and-crossprobe][req:Viewer state persistence]"

namespace {

std::vector<sim::Vector> tran(double peak) {
  return {sim::Vector{"time", "time", false, {0.0, 1e-9, 2e-9}, {}},
          sim::Vector{"out", "voltage", false, {0.0, peak, 0.0}, {}},
          sim::Vector{"in", "voltage", false, {1.8, 0.0, 1.8}, {}}};
}

std::vector<sim::Vector> ac() {
  return {sim::Vector{"frequency", "frequency", true, {1e3, 1e6}, {0.0, 0.0}},
          sim::Vector{"out", "voltage", true, {1.0, 0.0}, {0.0, 1.0}}};
}

struct Jobs {
  std::map<std::string, std::vector<sim::Vector>> plots{{"j1", tran(1.8)}, {"j2", tran(1.2)}, {"jac", ac()}};
  ViewerJobs view() {
    ViewerJobs jobs;
    jobs.vectors = [this](const std::string& job) -> const std::vector<sim::Vector>* {
      const auto it = plots.find(job);
      return it == plots.end() ? nullptr : &it->second;
    };
    jobs.corner = [](const std::string& job) { return job == "j1" ? std::string{"tt_27_1v8"} : std::string{"ss"}; };
    return jobs;
  }
};

std::vector<std::string> ok(const ViewerAnswer& answer) {
  INFO((answer.ok() ? std::string{} : answer.error().code + " " + answer.error().text));
  REQUIRE(answer.ok());
  return answer.value();
}

std::string error(const ViewerAnswer& answer) {
  REQUIRE_FALSE(answer.ok());
  return answer.error().code + " " + answer.error().text;
}

}  // namespace

TEST_CASE("sim view adds traces to stacked panels and sets the axes", INPUT_REQ) {
  WaveformViewer viewer;
  Jobs jobs;
  CHECK(ok(view_command(viewer, jobs.view(), {"panel", "add", "2"})) == std::vector<std::string>{"2"});
  CHECK(ok(view_command(viewer, jobs.view(), {"trace", "add", "j1", "tran1", "out"})) ==
        std::vector<std::string>{"v(out)"});
  CHECK(ok(view_command(viewer, jobs.view(), {"trace", "add", "j2", "tran1", "v(out)", "-panel", "2"})) ==
        std::vector<std::string>{"v(out) [ss]"});
  REQUIRE(viewer.size() == 2);
  CHECK(viewer.traces()[0].panel == 0);
  CHECK(viewer.traces()[1].panel == 1);
  CHECK(viewer.traces()[1].plot == "tran1");
  CHECK(viewer.legend(0) == "v(out) [tt_27_1v8]");

  CHECK(ok(view_command(viewer, jobs.view(), {"axis", "y", "log"})) == std::vector<std::string>{"log"});
  CHECK(viewer.y_log());
  CHECK(ok(view_command(viewer, jobs.view(), {"axis", "x", "log"})) == std::vector<std::string>{"log"});
  CHECK(viewer.range().log);
  CHECK(ok(view_command(viewer, jobs.view(), {"fit"})) == std::vector<std::string>{"0", "2.0000000000000001e-09"});

  // Inserting a panel above moves the panels below it.
  CHECK(ok(view_command(viewer, jobs.view(), {"panel", "add", "1"})) == std::vector<std::string>{"3"});
  CHECK(viewer.traces()[0].panel == 1);
  CHECK(viewer.traces()[1].panel == 2);
  // Removing a panel removes its traces.
  CHECK(ok(view_command(viewer, jobs.view(), {"panel", "remove", "3"})) == std::vector<std::string>{"2"});
  REQUIRE(viewer.size() == 1);
  CHECK(ok(view_command(viewer, jobs.view(), {"trace", "remove", "j1", "tran1", "v(out)"})) ==
        std::vector<std::string>{"0"});
  CHECK(ok(view_command(viewer, jobs.view(), {"panel", "remove", "1"})) == std::vector<std::string>{"1"});
  CHECK(error(view_command(viewer, jobs.view(), {"panel", "remove", "1"})) ==
        "SIM-CMD-001 sim view: the last panel cannot be removed");
}

TEST_CASE("sim view refuses unknown jobs, plots, vectors and panels", INPUT_REQ) {
  WaveformViewer viewer;
  Jobs jobs;
  CHECK(error(view_command(viewer, jobs.view(), {"trace", "add", "gone", "tran1", "out"})) ==
        "SIM-CMD-006 sim view: no job gone");
  CHECK(error(view_command(viewer, jobs.view(), {"trace", "add", "j1", "ac1", "out"})) ==
        "SIM-CMD-006 sim view: no plot ac1 in job j1");
  CHECK(error(view_command(viewer, jobs.view(), {"trace", "add", "j1", "tran1", "nope"})) ==
        "SIM-CMD-006 sim view: No vector nope in job j1");
  CHECK(error(view_command(viewer, jobs.view(), {"trace", "add", "j1", "tran1", "out", "-panel", "2"})) ==
        "SIM-CMD-004 sim view: panel 2 is not a panel number from 1 to 1");
  CHECK(ok(view_command(viewer, jobs.view(), {"trace", "add", "j1", "tran1", "out"})).size() == 1);
  CHECK(error(view_command(viewer, jobs.view(), {"trace", "add", "jac", "ac1", "out"})) ==
        "SIM-CMD-006 sim view: Cannot mix time and frequency scales in one viewer");
  CHECK(error(view_command(viewer, jobs.view(), {"trace", "remove", "j2", "tran1", "out"})) ==
        "SIM-CMD-006 sim view: no trace out of j2 tran1");
  CHECK(error(view_command(viewer, jobs.view(), {"trace", "add", "j1", "tran1", "in", "-mode", "phase"})) ==
        "SIM-CMD-001 sim view: -mode applies to complex vectors only");
  CHECK(error(view_command(viewer, jobs.view(), {"axis", "z", "log"})).starts_with("SIM-CMD-001 Usage: sim view"));
  CHECK(error(view_command(viewer, jobs.view(), {})).starts_with("SIM-CMD-001 Usage: sim view"));
}

// Review fix (R11-SHELL-1): the commands made views of more panels and
// traces than views.json allows, so the saved file was refused whole on the
// next load and every trace was lost.
TEST_CASE("sim view keeps to the panel and trace limits of views.json", PERSIST_REQ) {
  WaveformViewer viewer;
  Jobs jobs;
  for (std::size_t i = 0; i <= kMaxViewTraces; ++i) jobs.plots["t" + std::to_string(i)] = tran(1.0);
  while (viewer.panels() < kMaxViewPanels) {
    (void)ok(view_command(viewer, jobs.view(), {"panel", "add", std::to_string(viewer.panels() + 1)}));
  }
  CHECK(error(view_command(viewer, jobs.view(), {"panel", "add", "1"})) == "SIM-CMD-001 sim view: at most 64 panels");
  for (std::size_t i = 0; i < kMaxViewTraces; ++i) {
    (void)ok(view_command(viewer, jobs.view(), {"trace", "add", "t" + std::to_string(i), "tran1", "out"}));
  }
  REQUIRE(viewer.size() == kMaxViewTraces);
  CHECK(error(view_command(viewer, jobs.view(), {"trace", "add", "t1024", "tran1", "out"})) ==
        "SIM-CMD-001 sim view: at most 1024 traces");
  // Replacing a trace already shown is not a new trace.
  CHECK(ok(view_command(viewer, jobs.view(), {"trace", "add", "t0", "tran1", "out"})).size() == 1);
  CHECK(viewer.size() == kMaxViewTraces);
  CHECK(parse_view_state(view_state_json(capture_view_state(viewer))).ok());  // what is saved loads again
}

TEST_CASE("sim view sets a complex trace's display mode", INPUT_REQ) {
  WaveformViewer viewer;
  Jobs jobs;
  CHECK(ok(view_command(viewer, jobs.view(), {"trace", "add", "jac", "ac1", "out", "-mode", "phase-unwrap"})) ==
        std::vector<std::string>{"v(out) (phase)"});
  CHECK(viewer.traces()[0].mode == ComplexMode::phase);
  CHECK(viewer.traces()[0].unwrap);
  CHECK(viewer.range().log);  // an ac plot's x axis defaults to log
}

TEST_CASE("sim cursor sets or returns a cursor", INPUT_REQ) {
  WaveformViewer viewer;
  CHECK(ok(cursor_command(viewer, {"a"})).empty());  // not placed
  CHECK(ok(cursor_command(viewer, {"a", "2n"})) == std::vector<std::string>{"2.0000000000000001e-09"});
  CHECK(ok(cursor_command(viewer, {"b", "12e-9"})) == std::vector<std::string>{"1.2e-08"});
  CHECK(viewer.cursor_a() == 2e-9);
  CHECK(viewer.readout().delta_x == 12e-9 - 2e-9);  // the x unit (and 1/ΔX) comes with a trace
  CHECK(error(cursor_command(viewer, {"c"})) == "SIM-CMD-001 Usage: sim cursor a|b [<x>]");
  CHECK(error(cursor_command(viewer, {"a", "soon"})) == "SIM-CMD-004 sim cursor: soon is not a number");
}

// Regression pair (M9 R11): the viewer options reach the desktop viewer once
// a window attaches it; a session without one keeps the headless error.
TEST_CASE("Viewer options need a window headless and reach an attached viewer", HEADLESS_REQ) {
  Console c;
  c.inverter_testbench();
  const std::string job = c.ok({"run", "-wait"});
  CHECK(c.error({"view", "trace", "add", job, "tran1", "out"}) == "sim view: requires a layout or waveform window");
  CHECK(c.error({"cursor", "a", "1n"}) == "sim cursor: requires a layout or waveform window");
  CHECK(c.error({"probe", "-selection"}) == "sim probe: requires a layout or waveform window");

  WaveformViewer viewer;
  int changes = 0;
  ViewerHookParts parts;
  parts.viewer = &viewer;
  parts.jobs = session_viewer_jobs(c.editor.sim, std::make_shared<std::map<std::string, std::vector<sim::Vector>>>());
  parts.probe_selection = [] { return ViewerAnswer{std::vector<std::string>{"v(out)"}}; };
  parts.changed = [&changes] { ++changes; };
  c.editor.sim.viewer = viewer_hook(std::move(parts));

  CHECK(c.ok({"view", "trace", "add", job, "tran1", "out"}) == "v(out)");
  REQUIRE(viewer.size() == 1);
  CHECK(viewer.traces()[0].job == job);
  CHECK(c.ok({"cursor", "a", "1n"}) == "1.0000000000000001e-09");
  CHECK(c.ok({"probe", "-selection"}) == "v(out)");
  CHECK(changes == 3);
  CHECK(c.code({"view", "trace", "add", "no-such-job", "tran1", "out"}) == "SIM-CMD-006");
  // The options the viewer does not answer keep the window error.
  CHECK(c.error({"probe", "-device"}) == "sim probe: requires a layout or waveform window");
  CHECK(c.error({"annotate", "off"}) == "sim annotate: requires a layout or waveform window");
  CHECK(c.ok({"probe", "OUT"}) == "v(out)");  // the headless net probe is unchanged
}

TEST_CASE("Viewer commands from a script", "[cap:simulation-ui-and-crossprobe][req:Cursors and readouts]") {
  Console c;
  c.inverter_testbench();
  const std::string job = c.ok({"run", "-wait"});
  WaveformViewer viewer;
  ViewerHookParts parts;
  parts.viewer = &viewer;
  parts.jobs = session_viewer_jobs(c.editor.sim, std::make_shared<std::map<std::string, std::vector<sim::Vector>>>());
  c.editor.sim.viewer = viewer_hook(std::move(parts));
  CHECK(c.ok({"view", "panel", "add", "2"}) == "2");
  CHECK(c.ok({"view", "trace", "add", job, "tran1", "v(out)", "-panel", "2"}) == "v(out)");
  CHECK(c.ok({"cursor", "a", "2n"}) == "2.0000000000000001e-09");
  CHECK(c.ok({"cursor", "a"}) == "2.0000000000000001e-09");
  REQUIRE(viewer.size() == 1);
  CHECK(viewer.panels() == 2);
  CHECK(viewer.traces()[0].panel == 1);
  CHECK(viewer.cursor_a() == 2e-9);
}
