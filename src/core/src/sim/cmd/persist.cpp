// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Testbench persistence and its undo step (simulation-command "Testbench
// persistence"; layout-undo "Native undo events for Hefesto compound
// operations"): `simulations/<testbench>/testbench.json` records the DUT
// source, bindings, stimuli, extra lines, options, PDK, corner or sweep,
// analyses and save mode. One `sim` edit is one undo step whose events
// restore the previous testbench list and save the restored content; no
// cell changes.
//
// Owner: SIMCMD.

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/engine/job.hpp"
#include "hefesto/undo/undo_log.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim::cmdimpl {

namespace {

constexpr std::array<const char*, 4> kSourceKinds{"layout", "schematic", "netlist", "none"};
constexpr std::array<const char*, 3> kParasitics{"none", "c", "rc"};
constexpr std::array<const char*, 4> kStimulusKinds{"dc", "pulse", "sin", "pwl"};
constexpr std::array<const char*, 4> kSaveModes{"default", "all", "all+currents", "vectors"};

nlohmann::json stimuli_json(const Testbench& tb, const TestbenchExtras& extras) {
  nlohmann::json out = nlohmann::json::array();
  for (const Stimulus& s : tb.stimuli) {
    nlohmann::json j{{"name", s.name},
                     {"plus", s.plus},
                     {"minus", s.minus},
                     {"kind", kStimulusKinds[static_cast<std::size_t>(s.kind)]},
                     {"values", s.values},
                     {"supply", std::find(extras.supplies.begin(), extras.supplies.end(), s.name) !=
                                    extras.supplies.end()}};
    if (s.ac_magnitude) {
      j["ac"] = nlohmann::json::array({*s.ac_magnitude, s.ac_phase.value_or(0.0)});
    }
    out.push_back(std::move(j));
  }
  return out;
}

nlohmann::json sweep_json(const TestbenchExtras& extras) {
  constexpr std::array<const char*, 5> kModes{"lin-points", "lin-step", "dec", "oct", "list"};
  nlohmann::json sweeps = nlohmann::json::array();
  for (const SweepDefinition& s : extras.sweeps) {
    sweeps.push_back({{"variable", s.variable},
                      {"mode", kModes[static_cast<std::size_t>(s.mode)]},
                      {"start", s.start},
                      {"stop", s.stop},
                      {"step", s.step},
                      {"count", s.count},
                      {"values", s.values}});
  }
  nlohmann::json out{{"sweeps", std::move(sweeps)}, {"cornerSet", extras.corner_set}};
  if (extras.doe) {
    constexpr std::array<const char*, 4> kMethods{"full", "oat", "lhs", "random"};
    nlohmann::json factors = nlohmann::json::array();
    for (const DoeFactor& f : extras.doe->factors) {
      factors.push_back({{"variable", f.variable}, {"lo", f.lo}, {"hi", f.hi}, {"log", f.log}, {"levels", f.levels}});
    }
    out["doe"] = {{"method", kMethods[static_cast<std::size_t>(extras.doe->method)]},
                  {"points", extras.doe->points},
                  {"seed", extras.doe->seed},
                  {"factors", std::move(factors)}};
  }
  if (extras.monte_carlo) {
    const MonteCarloSpec& mc = *extras.monte_carlo;
    out["monteCarlo"] = {{"mode", std::string{mc_mode_name(mc.mode)}}, {"runs", mc.runs},
                         {"seed", mc.base_seed},  {"nominal", mc.nominal},
                         {"failed", mc.exclude_failed ? "exclude" : "fail"}};
    if (mc.stop) {
      out["monteCarlo"]["stop"] = *mc.stop;
    }
  }
  nlohmann::json corners = nlohmann::json::array();
  for (const CornerDefinition& c : extras.user_corners.corners) {
    corners.push_back({{"name", c.name}, {"words", c.words}, {"params", c.params}});
  }
  out["userCorners"] = std::move(corners);
  return out;
}

constexpr std::array<const char*, 4> kLimitKinds{"min", "max", "range", "target"};

nlohmann::json limit_json(const Limit& l) {
  nlohmann::json j{{"kind", kLimitKinds[static_cast<std::size_t>(l.kind)]}, {"a", l.a}};
  if (l.kind == Limit::Kind::range || l.kind == Limit::Kind::target) {
    j["b"] = l.b;
  }
  if (l.scale) {
    j["scale"] = *l.scale;
  }
  return j;
}

// M9 R10 (SIMMEAS): `sim meas` and `sim spec` definitions, each with its
// `meas add` text (measurement_text) so the file reads back the same way.
nlohmann::json measurements_json(const TestbenchExtras& extras) {
  nlohmann::json out = nlohmann::json::array();
  for (const Measurement& m : extras.measurements) {
    out.push_back({{"name", m.name},
                   {"kind", std::string{meas_kind_name(m.kind)}},
                   {"definition", measurement_text(m)},
                   {"imported", m.imported}});
  }
  return out;
}

nlohmann::json specs_json(const TestbenchExtras& extras) {
  nlohmann::json out = nlohmann::json::array();
  for (const CornerSpec& s : extras.specs) {
    nlohmann::json overrides = nlohmann::json::array();
    for (const auto& [glob, limit] : s.overrides) {
      overrides.push_back({{"corners", glob}, {"limit", limit_json(limit)}});
    }
    out.push_back({{"measurement", s.measurement},
                   {"limit", limit_json(s.limit)},
                   {"corners", s.corners},
                   {"overrides", std::move(overrides)}});
  }
  return out;
}

class TestbenchUndo final : public undo::Event {
 public:
  TestbenchUndo(platform::FileSystem& files, std::vector<Testbench> before, std::vector<Testbench> after)
      : files_(files), before_(std::move(before)), after_(std::move(after)) {}

  void undo(editor::EditorState& editor) override { restore(editor, before_, after_); }
  void redo(editor::EditorState& editor) override { restore(editor, after_, before_); }
  [[nodiscard]] std::string describe() const override { return "sim testbench edit"; }

 private:
  // Restores `to` and saves every testbench it holds; a testbench only in
  // `from` loses its file (undoing `testbench new`).
  void restore(editor::EditorState& editor, const std::vector<Testbench>& to, const std::vector<Testbench>& from) {
    editor.sim.testbenches = to;
    for (const Testbench& tb : to) {
      (void)save_testbench(files_, tb);
    }
    for (const Testbench& tb : from) {
      const bool kept = std::any_of(to.begin(), to.end(), [&](const Testbench& t) { return t.name == tb.name; });
      if (!kept) {
        (void)files_.remove("simulations/" + tb.name + "/testbench.json");
      }
    }
  }

  platform::FileSystem& files_;
  std::vector<Testbench> before_;
  std::vector<Testbench> after_;
};

}  // namespace

bool is_safe_testbench_name(std::string_view name) {
  // A testbench names a folder (simulations/<name>/) and is part of job ids.
  return is_safe_job_id(name) && name.size() <= 128 && name.find(' ') == std::string_view::npos;
}

std::string testbench_json(const Testbench& tb) {
  const TestbenchExtras& extras = extras_of(tb);
  nlohmann::json bindings = nlohmann::json::object();
  for (const PortBinding& b : tb.bindings) {
    bindings[b.port] = b.node;
  }
  nlohmann::json analyses = nlohmann::json::array();
  if (auto cards = analysis_cards(tb); cards.ok()) {
    for (const std::string& card : cards.value()) {
      analyses.push_back(card);
    }
  }
  nlohmann::json j{
      {"name", tb.name},
      {"dut",
       {{"kind", kSourceKinds[static_cast<std::size_t>(tb.dut.kind)]},
        {"name", tb.dut.name},
        {"subckt", tb.subckt},
        {"parasitics", kParasitics[static_cast<std::size_t>(tb.dut.parasitics)]},
        {"reuse", extras.layout.reuse}}},
      {"bindings", std::move(bindings)},
      {"stimuli", stimuli_json(tb, extras)},
      {"extra", tb.extra_lines},
      {"options", tb.options},
      {"pdk", tb.pdk},
      {"corner", tb.corner},
      {"runset", sweep_json(extras)},
      {"analyses", std::move(analyses)},
      {"save", {{"mode", kSaveModes[static_cast<std::size_t>(extras.save)]}, {"vectors", tb.saves}}},
      {"measurements", measurements_json(extras)},
      {"specs", specs_json(extras)},
  };
  if (extras.layout.cthresh) {
    j["dut"]["cthresh"] = *extras.layout.cthresh;
  }
  return j.dump(2) + "\n";
}

diag::Status save_testbench(platform::FileSystem& files, const Testbench& tb) {
  const platform::Path folder = platform::Path{"simulations"} / tb.name;
  if (auto status = files.create_directories(folder); !status.ok()) {
    return status;
  }
  return files.write_atomic(folder / "testbench.json", testbench_json(tb));
}

void record_testbench_undo(editor::EditorState& editor, platform::FileSystem& files, std::vector<Testbench> before,
                           std::vector<Testbench> after) {
  editor.undo.record(std::make_unique<TestbenchUndo>(files, std::move(before), std::move(after)));
}

}  // namespace hefesto::sim::cmdimpl
