// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// job.json (simulation-analyses-and-results "Result storage") and the
// 10 Hz progress throttle ("Progress reporting", Q-SIM-14). M9 R7.
//
// Owner: SIMRES.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>
#include <vector>

#include "hefesto/sim/probe/net_name_map.hpp"
#include "hefesto/sim/result/job_json.hpp"
#include "hefesto/sim/result/progress.hpp"

namespace sim = hefesto::sim;

TEST_CASE("job.json lists the keys of Result storage in order",
          "[cap:simulation-analyses-and-results][req:Result storage]") {
  sim::JobMetadata job;
  job.id = "20261105-143000-inv_tran-tt_27_1v8";
  job.testbench = "inv_tran";
  job.corner = "tt_27_1v8";
  job.state = "cancelled";
  job.partial = true;
  job.deck_sha256 = std::string(64, 'a');
  job.engine_version = "47-hefesto2";
  job.hefesto_version = "0.0.0";
  job.platform = "macos-arm64";
  job.title = "inv";
  job.plots = {sim::Plot{"ac1", {sim::Vector{"frequency", "frequency", true, {}, {}},
                                 sim::Vector{"vdd#branch", "current", true, {}, {}}}}};
  const std::string text = sim::render_job_json(job);
  const std::vector<std::string> keys{"\"id\"",           "\"testbench\"",     "\"corner\"",  "\"state\"",
                                      "\"partial\"",      "\"deckSha256\"",    "\"pdk\"",     "\"engineVersion\"",
                                      "\"hefestoVersion\"", "\"platform\"",    "\"started\"", "\"finished\"",
                                      "\"plots\"",        "\"netMap\""};
  std::size_t at = 0;
  for (const std::string& key : keys) {
    INFO(key);
    const std::size_t found = text.find(key, at);
    REQUIRE(found != std::string::npos);
    at = found;
  }
  CHECK(text.find("\"pdk\": null") != std::string::npos);
  CHECK(text.find("\"started\": null") != std::string::npos);
  CHECK(text.find("\"netMap\": null") != std::string::npos);
  CHECK(text.find("\"displayName\": \"i(vdd)\"") != std::string::npos);
  CHECK(text.find("\"type\": \"ac\"") != std::string::npos);
  CHECK(text.find("\"scale\": \"frequency\"") != std::string::npos);
  CHECK(text.ends_with("}\n"));
}

TEST_CASE("job.json carries the net-name map and the PDK descriptor",
          "[cap:simulation-analyses-and-results][req:Result storage]") {
  const sim::NetNameMap map{{sim::NetNameEntry{"out", "OUT", "xdut.out", {{"x0"}, {12, 34}}, {}}}};
  sim::JobMetadata job;
  job.pdk = "sky130A";
  job.pdk_version = "hefesto-bundled-1";
  job.net_map = &map;
  job.started = std::chrono::system_clock::time_point{};
  const std::string text = sim::render_job_json(job);
  CHECK(text.find("\"name\": \"sky130A\"") != std::string::npos);
  CHECK(text.find("\"version\": \"hefesto-bundled-1\"") != std::string::npos);
  CHECK(text.find("\"layoutName\": \"out\"") != std::string::npos);
  CHECK(text.find("\"simName\": \"xdut.out\"") != std::string::npos);
  CHECK(text.find("\"x\": 12") != std::string::npos);
  CHECK(text.find("\"started\": \"" + sim::iso8601_local(*job.started) + "\"") != std::string::npos);
}

// M9 R7 fix pass: the deck title, vector names and net names come from user
// files; nlohmann's dump threw on invalid UTF-8, after store_job had written
// the other files, so job.json was missing.
TEST_CASE("job.json replaces invalid UTF-8 in names instead of failing",
          "[cap:simulation-analyses-and-results][req:Result storage]") {
  const std::string latin1 = "caf\xE9";  // "café" in Latin-1
  const sim::NetNameMap map{{sim::NetNameEntry{latin1, latin1, "xdut." + latin1, {{}, {0, 0}}, {}}}};
  sim::JobMetadata job;
  job.id = "j";
  job.title = latin1;
  job.net_map = &map;
  job.plots = {sim::Plot{"op1", {sim::Vector{"v(" + latin1 + ")", "voltage", false, {}, {}}}}};
  std::string text;
  REQUIRE_NOTHROW(text = sim::render_job_json(job));
  CHECK(text.find("caf\xEF\xBF\xBD") != std::string::npos);  // U+FFFD
  CHECK(text.find(latin1 + "\"") == std::string::npos);
}

TEST_CASE("Progress shown at most 10 times per second",
          "[cap:simulation-analyses-and-results][req:Progress reporting]") {
  using Clock = sim::ProgressThrottle::Clock;
  sim::ProgressThrottle throttle;
  const Clock::time_point t0{};
  CHECK(throttle.admit(t0));
  std::size_t shown = 1;
  for (int ms = 1; ms <= 1000; ++ms) {  // a status every millisecond for one second
    shown += throttle.admit(t0 + std::chrono::milliseconds(ms)) ? 1U : 0U;
  }
  CHECK(shown == 11);  // at 0, 100, ..., 1000 ms
  CHECK_FALSE(throttle.admit(t0 + std::chrono::milliseconds(1001)));
  CHECK(throttle.admit(t0 + std::chrono::milliseconds(1002), true));  // the job's end is always shown
}
