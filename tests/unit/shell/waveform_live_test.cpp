// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A running job's streamed points in the Waveforms viewer (M9 R11, task
// 17.2; simulation-ui-and-crossprobe "Live waveforms during a run"): the
// job manager keeps them in JobRecord::live; the window redraws the job's
// traces from them at most 10 times per second (LiveTraces::due), and the
// stored final vectors replace them when the job ends.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>
#include <vector>

#include "hefesto/shell/waveform_model.hpp"

using namespace hefesto;
using namespace hefesto::shell;

#define LIVE_REQ "[cap:simulation-ui-and-crossprobe][req:Live waveforms during a run]"

TEST_CASE("Live points are redrawn at most 10 times per second, and only when they changed", LIVE_REQ) {
  LiveTraces live;
  sim::LivePoints points;
  points.serial = 1;
  const auto t0 = LiveTraces::Clock::time_point{} + std::chrono::seconds(5);
  CHECK(live.due(points, t0));       // the first look
  CHECK_FALSE(live.due(points, t0 + std::chrono::milliseconds(500)));  // nothing new
  points.serial = 2;
  CHECK_FALSE(live.due(points, t0 + std::chrono::milliseconds(50)));   // within 100 ms
  CHECK(live.due(points, t0 + std::chrono::milliseconds(100)));
  points.serial = 3;
  live.reset();  // another job: the next look is due at once
  CHECK(live.due(points, t0 + std::chrono::milliseconds(120)));
}

TEST_CASE("A running transient is drawn from its streamed points, then from its stored vectors", LIVE_REQ) {
  sim::LivePoints points;
  points.vectors = {sim::Vector{"time", "time", false, {0.0, 1e-9}, {}},
                    sim::Vector{"v(out)", "", false, {0.0, 0.9}, {}}};
  points.serial = 1;
  WaveformViewer viewer;
  REQUIRE(viewer.add("job", "", points.vectors, "v(out)").index);
  CHECK(viewer.update_job("job", points.vectors, false) == 1);
  CHECK(viewer.traces()[0].live);
  CHECK(viewer.traces()[0].x.size() == 2);
  // More points stream in.
  points.vectors[0].real.push_back(2e-9);
  points.vectors[1].real.push_back(1.8);
  CHECK(viewer.update_job("job", points.vectors, false) == 1);
  CHECK(viewer.traces()[0].re == std::vector<double>{0.0, 0.9, 1.8});
  // The job completes: its stored vectors replace the points, not live.
  const std::vector<sim::Vector> final{sim::Vector{"time", "time", false, {0.0, 1e-9, 2e-9, 3e-9}, {}},
                                       sim::Vector{"v(out)", "voltage", false, {0.0, 0.9, 1.8, 1.8}, {}}};
  CHECK(viewer.update_job("job", final, true) == 1);
  CHECK_FALSE(viewer.traces()[0].live);
  CHECK(viewer.traces()[0].x.size() == 4);
}
