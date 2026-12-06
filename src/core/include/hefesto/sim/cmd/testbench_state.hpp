// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What the `sim` command keeps of a testbench beyond sim::Testbench
// (capability simulation-command "Subcommand table", "Testbench
// persistence"; simulation-sweeps "Sweep command options",
// simulation-corners "Corner command options", simulation-monte-carlo
// "Monte Carlo command options"). Testbench::extras points at one immutable
// TestbenchExtras; a command that changes it copies it, so an undo snapshot
// of the testbench list keeps the old one.
//
// Owner: SIMCMD (openspec/changes/m9-lvs-simulation design.md D3; M9 R4,
// task 14.1).

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/sim/deck/deck.hpp"
#include "hefesto/sim/meas/meas.hpp"
#include "hefesto/sim/result/analysis.hpp"
#include "hefesto/sim/runset/corners.hpp"
#include "hefesto/sim/runset/montecarlo.hpp"
#include "hefesto/sim/runset/sweep.hpp"
#include "hefesto/sim/runset/verdict.hpp"

namespace hefesto::sim {

/// `sim save`: the saved-vector mode.
enum class SaveMode : std::uint8_t { defaults, all, all_currents, vectors };

/// `sim dut layout` options kept for the layout source (task 13.4 prepares
/// it): `-cthresh <fF>` and `-reuse`.
struct LayoutDutOptions {
  std::optional<double> cthresh;
  bool reuse = false;
};

/// The unnamed corner set of `sim corner sweep` (simulation-corners
/// "User-defined corners and corner sets").
inline constexpr std::string_view kSweepCornerSet = "sweep";

struct TestbenchExtras {
  bool current = false;                 // the current testbench (`sim testbench select`)
  std::vector<Analysis> analyses;       // `sim analysis add`, rendered into Testbench::lines
  std::vector<std::string> supplies;    // stimuli defined with `-supply`
  SaveMode save = SaveMode::defaults;
  LayoutDutOptions layout;
  std::vector<SweepDefinition> sweeps;  // outermost first, in order of `add`
  std::optional<DoeBlock> doe;
  std::string corner_set;               // selected for `run -all` / `corners run`; empty: the PDK default
  UserCorners user_corners;             // `corners define`, `corners set`, `corner sweep`
  std::optional<MonteCarloSpec> monte_carlo;
  std::vector<StatParameter> stat_parameters;
  // Added in M9 R10 (SIMMEAS, task 15.4): `sim meas` and `sim spec`
  // (simulation-measurements-and-statistics "Measurement and statistics
  // command options"), in definition order.
  std::vector<Measurement> measurements;
  std::vector<CornerSpec> specs;
};

/// The extras of `tb`, or the defaults when it has none.
[[nodiscard]] const TestbenchExtras& extras_of(const Testbench& tb);

}  // namespace hefesto::sim
