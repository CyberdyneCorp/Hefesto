// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop's simulation controls (openspec/changes/m9-lvs-simulation
// design D23, tasks.md 17.2; DESIGN board docs/design/mockups/Waveforms.dc.html;
// capability simulation-command "Subcommand table", simulation-engine-embedding
// "Worker availability"):
//
//   - simulate_button_view: the top bar's Simulate button. Enabled unless no
//     worker can start (sim::Session::engine `unavailable`); then disabled
//     with the tooltip `simulation engine unavailable: <reason>` (the text
//     `sim run` fails with);
//   - testbench_panel_view: the testbench panel the button opens: the
//     session's testbenches (DUT, PDK, corner, analyses) and its actions,
//     each a command line (`sim run`, `sim run -all`, `schematic simulate`),
//     so the panel does what a script does;
//   - latest_job: the newest job of the session whose vectors the viewer can
//     show (running for live traces, or ended with vectors).
//
// Toolkit-free and unit-tested (tests/unit/shell/sim_simulate_test.cpp).
//
// Owner: SHELL (M9 R10, task 17.2).

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "hefesto/sim/session.hpp"

namespace hefesto::shell {

struct SimulateButtonView {
  bool enabled = true;
  std::string tooltip;

  friend bool operator==(const SimulateButtonView&, const SimulateButtonView&) = default;
};

/// The engine-unavailable tooltip's prefix (sim run's text).
inline constexpr std::string_view kEngineUnavailable = "simulation engine unavailable: ";

[[nodiscard]] SimulateButtonView simulate_button_view(const sim::Session& session);

/// One testbench of the panel.
struct TestbenchRow {
  std::string name;
  std::string dut;       // `layout inv (rc)`, `schematic tb.sch`, `spice inv.spice`, `raw deck`
  std::string pdk;
  std::string corner;
  std::vector<std::string> analyses;  // the analysis cards, as written (`.tran 10p 20n`)
};

/// One action of the panel: a command line.
struct SimAction {
  std::string label;
  std::string command;
  bool enabled = true;
  std::string tooltip;
};

struct TestbenchPanelView {
  std::string notice;  // empty, or why nothing can run
  std::vector<TestbenchRow> rows;
  std::vector<SimAction> actions;
};

/// The panel for `session`; `schematic_open`: a schematic document is open
/// in the Schematic tab (its `schematic simulate` is offered).
[[nodiscard]] TestbenchPanelView testbench_panel_view(const sim::Session& session, bool schematic_open);

/// The newest job of `session` whose vectors can be shown: running or
/// paused (live traces), or ended with vectors; nullopt when none.
[[nodiscard]] std::optional<sim::JobId> latest_job(const sim::Session& session);

/// The newest stored job of `session` (`sim import`, or a job stored in an
/// earlier session) that the job manager does not hold; nullopt when none.
/// Its vectors are read from `<results root>/<id>/result.raw`.
[[nodiscard]] std::optional<sim::JobId> latest_stored_job(const sim::Session& session);

}  // namespace hefesto::shell
