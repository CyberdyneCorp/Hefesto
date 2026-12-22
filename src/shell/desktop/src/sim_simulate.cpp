// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop's simulation controls (hefesto/shell/sim_simulate.hpp).
//
// Owner: SHELL (M9 R10, task 17.2).

#include "hefesto/shell/sim_simulate.hpp"

#include <array>
#include <cctype>
#include <string_view>

namespace hefesto::shell {

namespace {

std::string dut_text(const sim::CircuitSource& dut) {
  switch (dut.kind) {
    case sim::CircuitSource::Kind::layout: {
      static constexpr std::array<std::string_view, 3> kModes{"", " (c)", " (rc)"};
      return "layout " + dut.name + std::string{kModes[static_cast<std::size_t>(dut.parasitics) % kModes.size()]};
    }
    case sim::CircuitSource::Kind::schematic:
      return "schematic " + dut.name;
    case sim::CircuitSource::Kind::spice:
      return "spice " + dut.name;
    case sim::CircuitSource::Kind::raw:
      break;
  }
  return "raw deck";
}

// An analysis card: `.tran`, `.ac`, `.dc`, `.op`, `.noise`, `.tf`, `.sens`
// (any case), as written.
bool analysis_card(std::string_view line) {
  static constexpr std::array<std::string_view, 7> kCards{".tran", ".ac", ".dc", ".op", ".noise", ".tf", ".sens"};
  std::string word;
  for (const char c : line) {
    if (std::isspace(static_cast<unsigned char>(c)) != 0) break;
    word += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  for (const std::string_view card : kCards) {
    if (word == card) return true;
  }
  return false;
}

TestbenchRow row_of(const sim::Testbench& tb) {
  TestbenchRow row{tb.name, dut_text(tb.dut), tb.pdk, tb.corner.empty() ? std::string{"default"} : tb.corner, {}};
  for (const std::string& line : tb.lines) {
    if (analysis_card(line)) row.analyses.push_back(line);
  }
  return row;
}

// A job the viewer can show: running (live traces) or ended with vectors.
bool shown(const sim::JobRecord& record) {
  switch (record.job.state) {
    case sim::JobState::running:
    case sim::JobState::paused:
      return true;
    case sim::JobState::completed:
    case sim::JobState::cancelled:
    case sim::JobState::failed:
      return !sim::result_vectors(record).empty();
    default:
      return false;
  }
}

}  // namespace

SimulateButtonView simulate_button_view(const sim::Session& session) {
  if (session.engine == sim::EngineStatus::unavailable) {
    return SimulateButtonView{false, std::string{kEngineUnavailable} + session.engine_reason};
  }
  return SimulateButtonView{true, "Simulate: the testbench panel (sim run); results open in the Waveforms tab"};
}

TestbenchPanelView testbench_panel_view(const sim::Session& session, bool schematic_open) {
  TestbenchPanelView view;
  const SimulateButtonView button = simulate_button_view(session);
  for (const sim::Testbench& tb : session.testbenches) view.rows.push_back(row_of(tb));
  const bool has_testbench = !view.rows.empty();
  if (!button.enabled) {
    view.notice = button.tooltip;
  } else if (!has_testbench && !schematic_open) {
    view.notice = "No testbench: sim testbench new <name>, or open a schematic testbench";
  }
  const bool can_run = button.enabled && has_testbench;
  const std::string run_tip = can_run ? "" : (button.enabled ? "No testbench" : button.tooltip);
  view.actions.push_back(SimAction{"Run", "sim run", can_run, run_tip.empty() ? "sim run: the current testbench" : run_tip});
  view.actions.push_back(
      SimAction{"Run corners", "sim run -all", can_run, run_tip.empty() ? "sim run -all: every corner" : run_tip});
  if (schematic_open) {
    view.actions.push_back(SimAction{"Simulate schematic", "schematic simulate", button.enabled,
                                     button.enabled ? "schematic simulate: the open testbench schematic"
                                                    : button.tooltip});
  }
  return view;
}

std::optional<sim::JobId> latest_stored_job(const sim::Session& session) {
  for (auto it = session.stored_jobs.rbegin(); it != session.stored_jobs.rend(); ++it) {
    if (session.jobs.record(*it) == nullptr) return *it;
  }
  return std::nullopt;
}

std::optional<sim::JobId> latest_job(const sim::Session& session) {
  const std::vector<sim::JobId> ids = session.jobs.ids();
  for (auto it = ids.rbegin(); it != ids.rend(); ++it) {
    const sim::JobRecord* record = session.jobs.record(*it);
    if (record != nullptr && shown(*record)) return *it;
  }
  return std::nullopt;
}

}  // namespace hefesto::shell
