// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The waveform viewer's model (capability simulation-ui-and-crossprobe;
// openspec/changes/m9-lvs-simulation task 17.2, Waveforms half, M9 R10):
// traces from a job's vectors, the legend, refused scale mixes, tick and
// readout labels, cursors, complex display, decimated rendering ("Glitch
// remains visible") and live traces.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <string>
#include <vector>

#include "hefesto/shell/waveform_model.hpp"

using namespace hefesto;
using namespace hefesto::shell;
using Catch::Approx;

#define LAYOUT_REQ "[cap:simulation-ui-and-crossprobe][req:Waveform viewer layout]"
#define AXES_REQ "[cap:simulation-ui-and-crossprobe][req:Axes, units and complex display]"
#define CURSOR_REQ "[cap:simulation-ui-and-crossprobe][req:Cursors and readouts]"
#define PERF_REQ "[cap:simulation-ui-and-crossprobe][req:Waveform rendering performance]"
#define LIVE_REQ "[cap:simulation-ui-and-crossprobe][req:Live waveforms during a run]"

namespace {

sim::Vector vec(std::string name, std::string type, std::vector<double> values) {
  return sim::Vector{std::move(name), std::move(type), false, std::move(values), {}};
}

std::vector<sim::Vector> tran(std::vector<double> out) {
  std::vector<double> t(out.size());
  for (std::size_t i = 0; i < t.size(); ++i) t[i] = static_cast<double>(i) * 1e-9;
  return {vec("time", "time", t), vec("out", "voltage", std::move(out))};
}

}  // namespace

TEST_CASE("Corner overlay", LAYOUT_REQ) {
  WaveformViewer viewer;
  const auto tt = viewer.add("job-1", "tt_27_1v8", tran({0, 1, 2}), "v(out)");
  REQUIRE(tt.index);
  CHECK(viewer.legend(0) == "v(out)");  // one job: no corner
  const auto ss = viewer.add("job-2", "ss_m40_1v62", tran({0, 0.5, 1}), "out");
  REQUIRE(ss.index);
  CHECK(viewer.size() == 2);
  CHECK(viewer.legend(0) == "v(out) [tt_27_1v8]");
  CHECK(viewer.legend(1) == "v(out) [ss_m40_1v62]");
  // The same vector of the same job replaces its trace.
  CHECK(viewer.add("job-2", "ss_m40_1v62", tran({0, 0.6, 1.2}), "v(out)").index == 1U);
  CHECK(viewer.size() == 2);
  CHECK(viewer.traces()[1].re[1] == 0.6);
  viewer.remove(0);
  CHECK(viewer.legend(0) == "v(out)");
}

TEST_CASE("A plot of another scale type is refused", LAYOUT_REQ) {
  WaveformViewer viewer;
  REQUIRE(viewer.add("job-1", "", tran({0, 1}), "out").index);
  const std::vector<sim::Vector> ac{vec("frequency", "frequency", {1, 10}), vec("out", "voltage", {1, 2})};
  const auto refused = viewer.add("job-2", "", ac, "out");
  CHECK_FALSE(refused.index);
  CHECK(refused.error == "Cannot mix time and frequency scales in one viewer");
  CHECK(viewer.add("job-1", "", tran({0, 1}), "nope").error == "No vector nope in job job-1");
  viewer.clear();
  CHECK(viewer.add("job-2", "", ac, "out").index);  // an empty viewer takes any scale
}

TEST_CASE("Tick labels", AXES_REQ) {
  CHECK(si_label(5e-9) == "5n");
  CHECK(si_label(10e-9) == "10n");
  CHECK(si_label(15e-9, "s") == "15n s");
  CHECK(si_label(0.0, "V") == "0 V");
  CHECK(si_label(1.2, "V") == "1.2 V");
  CHECK(si_label(1e8, "Hz") == "100M Hz");
  CHECK(si_label(2.5e-6, "A") == "2.5µ A");
  CHECK(si_label(3e12) == "3T");
  CHECK(si_label(1e-16) == "0.1f");
  CHECK(si_label(-650e-3, "V") == "-650m V");
  CHECK(si_label(123456.0) == "123.5k");  // 4 significant digits
  CHECK(unit_of("time") == "s");
  CHECK(unit_of("frequency") == "Hz");
  CHECK(unit_of("voltage") == "V");
  CHECK(unit_of("current") == "A");
  CHECK(unit_of("notype").empty());
}

TEST_CASE("Complex display modes", AXES_REQ) {
  WaveformViewer viewer;
  sim::Vector out{"out", "voltage", true, {0.0, -1.0, -1.0}, {1.0, 0.0, -1e-9}};
  const std::vector<sim::Vector> ac{vec("frequency", "frequency", {1, 10, 100}), out};
  REQUIRE(viewer.add("job", "", ac, "v(out)").index);
  const WaveformTrace& t = viewer.traces()[0];
  CHECK(t.mode == ComplexMode::db);  // the default
  CHECK(displayed(t)[0] == Approx(0.0));
  CHECK(viewer.legend(0) == "v(out) (db)");
  REQUIRE(viewer.set_mode(0, ComplexMode::phase));
  CHECK(displayed(viewer.traces()[0])[0] == Approx(90.0));
  CHECK(displayed(viewer.traces()[0])[1] == Approx(180.0));    // (-180, 180]
  CHECK(displayed(viewer.traces()[0])[2] == Approx(-180.0).margin(1e-6));
  REQUIRE(viewer.set_mode(0, ComplexMode::phase, true));       // unwrapped
  CHECK(displayed(viewer.traces()[0])[2] == Approx(180.0).margin(1e-6));
  REQUIRE(viewer.set_mode(0, ComplexMode::mag));
  CHECK(displayed(viewer.traces()[0])[1] == Approx(1.0));
  REQUIRE(viewer.set_mode(0, ComplexMode::re));
  CHECK(displayed(viewer.traces()[0])[1] == -1.0);
  REQUIRE(viewer.set_mode(0, ComplexMode::im));
  CHECK(displayed(viewer.traces()[0])[0] == 1.0);
  CHECK(complex_mode_from("phase") == ComplexMode::phase);
  CHECK_FALSE(complex_mode_from("deg"));
  // A frequency plot fits on a log axis; a real trace has no modes.
  CHECK(viewer.range().log);
  WaveformViewer real;
  REQUIRE(real.add("job", "", tran({0, 1}), "out").index);
  CHECK_FALSE(real.set_mode(0, ComplexMode::phase));
  CHECK_FALSE(real.range().log);
}

TEST_CASE("Period readout", CURSOR_REQ) {
  WaveformViewer viewer;
  std::vector<double> ramp(21);
  for (std::size_t i = 0; i < ramp.size(); ++i) ramp[i] = 0.1 * static_cast<double>(i);
  REQUIRE(viewer.add("job", "", tran(ramp), "out").index);
  viewer.set_cursor_a(2e-9);
  viewer.set_cursor_b(12e-9);
  const CursorReadout r = viewer.readout();
  CHECK(r.delta_text() == "ΔX = 10n s");
  CHECK(r.inverse_text() == "1/ΔX = 100M Hz");
  REQUIRE(r.traces.size() == 1);
  CHECK(*r.traces[0].at_a == Approx(0.2));
  CHECK(*r.traces[0].at_b == Approx(1.2));
  CHECK(*r.traces[0].delta == Approx(1.0));
  // Between samples: linear interpolation; outside the plot: no value.
  viewer.set_cursor_a(2.5e-9);
  viewer.set_cursor_b(30e-9);
  const CursorReadout outside = viewer.readout();
  CHECK(*outside.traces[0].at_a == Approx(0.25));
  CHECK_FALSE(outside.traces[0].at_b);
  CHECK_FALSE(outside.traces[0].delta);
  // No 1/ΔX on a frequency axis.
  WaveformViewer ac;
  REQUIRE(ac.add("j", "", {vec("frequency", "frequency", {1, 2}), vec("out", "voltage", {1, 2})}, "out").index);
  ac.set_cursor_a(1.0);
  ac.set_cursor_b(2.0);
  CHECK(ac.readout().inverse_text().empty());
  CHECK(ac.readout().delta_text() == "ΔX = 1 Hz");
}

TEST_CASE("Glitch remains visible", PERF_REQ) {
  constexpr std::size_t kPoints = 1'000'000;
  std::vector<double> x(kPoints);
  std::vector<double> y(kPoints, 0.0);
  for (std::size_t i = 0; i < kPoints; ++i) x[i] = static_cast<double>(i) * 1e-12;
  const std::size_t glitch = 654'321;
  y[glitch] = 1.8;
  const TraceDrawing d = decimate(x, y, x.front(), x.back(), 800);
  REQUIRE(d.decimated);
  CHECK(d.spans.size() == 800);
  const std::size_t column = static_cast<std::size_t>((x[glitch] - x.front()) / (x.back() - x.front()) * 800.0);
  for (const ColumnSpan& s : d.spans) {
    CHECK(s.lo == 0.0);
    CHECK(s.hi == (s.column == column ? 1.8 : 0.0));
  }
}

TEST_CASE("Few samples are drawn as they are", PERF_REQ) {
  const std::vector<double> x{0, 1, 2, 3};
  const std::vector<double> y{0, 5, 1, 4};
  const TraceDrawing d = decimate(x, y, 0.5, 3.0, 800);
  CHECK_FALSE(d.decimated);
  CHECK(d.points == std::vector<std::pair<double, double>>{{1, 5}, {2, 1}, {3, 4}});
  CHECK(decimate(x, y, 3.0, 3.0, 800).points.empty());  // an empty range
  const TraceDrawing two = decimate(x, y, 0.0, 3.0, 2);
  REQUIRE(two.decimated);
  CHECK(two.spans == std::vector<ColumnSpan>{{0, 0, 5}, {1, 1, 4}});
}

TEST_CASE("Live then final", LIVE_REQ) {
  WaveformViewer viewer;
  LiveTraces live;
  const auto t0 = LiveTraces::Clock::time_point{} + std::chrono::seconds(1);
  live.add("time", 0.0);
  live.add("v(out)", 0.0);
  live.add("time", 1e-9);
  live.add("v(out)", 0.5);
  const auto first = live.take(t0);
  REQUIRE(first);
  REQUIRE(viewer.add("job", "", *first, "v(out)").index);
  CHECK(viewer.update_job("job", *first, false) == 1);
  CHECK(viewer.traces()[0].live);
  live.add("time", 2e-9);
  live.add("v(out)", 1.0);
  CHECK_FALSE(live.take(t0 + std::chrono::milliseconds(50)));  // at most 10 times per second
  const auto second = live.take(t0 + std::chrono::milliseconds(100));
  REQUIRE(second);
  CHECK(viewer.update_job("job", *second, false) == 1);
  CHECK(viewer.traces()[0].re.size() == 3);
  CHECK_FALSE(live.take(t0 + std::chrono::seconds(5)));  // nothing new
  // The job completes: the stored vector replaces the live points.
  CHECK(viewer.update_job("job", tran({0, 0.5, 1, 1.5}), true) == 1);
  CHECK_FALSE(viewer.traces()[0].live);
  CHECK(viewer.traces()[0].re.size() == 4);
  CHECK(viewer.update_job("other", tran({0}), true) == 0);
}

TEST_CASE("Fit and zoom keep the y data", "[cap:simulation-ui-and-crossprobe][req:Viewer input on every platform]") {
  WaveformViewer viewer;
  std::vector<double> y(21, 0.0);
  REQUIRE(viewer.add("job", "", tran(y), "out").index);
  CHECK(viewer.range().lo == 0.0);
  CHECK(viewer.range().hi == Approx(20e-9));
  viewer.zoom(10e-9, 2.0);  // a horizontal pinch to 2x around 10 ns
  CHECK(viewer.range().lo == Approx(5e-9));
  CHECK(viewer.range().hi == Approx(15e-9));
  viewer.fit();
  CHECK(viewer.range().hi == Approx(20e-9));
}
