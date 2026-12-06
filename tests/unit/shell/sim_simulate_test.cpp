// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Simulate button and the testbench panel (capability
// simulation-ui-and-crossprobe "Simulate button"; openspec/changes/
// m9-lvs-simulation task 17.2, Waveforms half, M9 R10).

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/shell/sim_simulate.hpp"

using namespace hefesto;
using namespace hefesto::shell;

#define BUTTON_REQ "[cap:simulation-ui-and-crossprobe][req:Simulate button]"

TEST_CASE("Worker missing", BUTTON_REQ) {
  sim::Session session;
  session.engine = sim::EngineStatus::unavailable;
  session.engine_reason = "hefesto-simd not found";
  const SimulateButtonView view = simulate_button_view(session);
  CHECK_FALSE(view.enabled);
  CHECK(view.tooltip == "simulation engine unavailable: hefesto-simd not found");
  const TestbenchPanelView panel = testbench_panel_view(session, true);
  CHECK(panel.notice == view.tooltip);
  for (const SimAction& a : panel.actions) {
    CHECK_FALSE(a.enabled);
    CHECK(a.tooltip == view.tooltip);
  }
}

TEST_CASE("The Simulate button opens the testbench panel", BUTTON_REQ) {
  sim::Session session;  // engine status unknown until the first run: the button is enabled
  CHECK(simulate_button_view(session).enabled);
  TestbenchPanelView panel = testbench_panel_view(session, false);
  CHECK(panel.notice == "No testbench: sim testbench new <name>, or open a schematic testbench");
  REQUIRE(panel.actions.size() == 2);
  CHECK(panel.actions[0].command == "sim run");
  CHECK_FALSE(panel.actions[0].enabled);
  CHECK(panel.actions[0].tooltip == "No testbench");

  sim::Testbench tb;
  tb.name = "tb_inv";
  tb.dut = sim::CircuitSource{sim::CircuitSource::Kind::layout, "inv", sim::ParasiticMode::rc};
  tb.pdk = "sky130A";
  tb.lines = {".save all", ".tran 10p 20n", ".OP"};
  session.testbenches.push_back(tb);
  session.engine = sim::EngineStatus::available;
  panel = testbench_panel_view(session, true);
  CHECK(panel.notice.empty());
  REQUIRE(panel.rows.size() == 1);
  CHECK(panel.rows[0].name == "tb_inv");
  CHECK(panel.rows[0].dut == "layout inv (rc)");
  CHECK(panel.rows[0].corner == "default");
  CHECK(panel.rows[0].analyses == std::vector<std::string>{".tran 10p 20n", ".OP"});
  REQUIRE(panel.actions.size() == 3);
  CHECK(panel.actions[0].enabled);
  CHECK(panel.actions[1].command == "sim run -all");
  CHECK(panel.actions[2].command == "schematic simulate");
  CHECK(panel.actions[2].enabled);
}

TEST_CASE("No job is shown before a run", "[cap:simulation-ui-and-crossprobe][req:Waveform viewer layout]") {
  sim::Session session;
  CHECK_FALSE(latest_job(session));
  CHECK_FALSE(latest_stored_job(session));
  session.stored_jobs = {"20261205-120000-import", "20261205-120100-import"};  // `sim import`
  CHECK(latest_stored_job(session) == std::optional<sim::JobId>{"20261205-120100-import"});
}
