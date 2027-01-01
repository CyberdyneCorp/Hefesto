// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Static and dynamic IR-drop analysis of supply nets (capability
// reliability-ir-drop, "Static analysis", "Dynamic analysis", "Branch
// currents", "Drop budget and violations"; design D8): the grid of each
// analysis network with its sources and loads, solved by the SOLVER
// module; per-node drops (maximum and first time for dynamic runs), branch
// currents, device drops against the budget (REL-IR-010, sorted by drop
// then device) and the per-supply summaries (REL-IR-011). Pure: no
// session, no files.
//
// Owner: IR.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/reliability/ir/loads.hpp"
#include "hefesto/reliability/ir/supply.hpp"
#include "hefesto/reliability/network/network.hpp"
#include "hefesto/reliability/solver/solver.hpp"

namespace hefesto::reliability {

/// One supply net to analyse.
struct NetInput {
  const AnalysisNetwork* network = nullptr;
  Supply supply;
  /// The node of each of supply.sources (nullopt: the source touches no node
  /// of the network and is not used).
  std::vector<std::optional<std::size_t>> source_nodes;
  NetLoads loads;              // one waveform per network->loads
  std::vector<double> node_cap;  // F per node (dynamic runs); empty: none
  /// Added in R3 (task 9.2, `cosim`): the co-simulated voltage of each node
  /// (one waveform per network->nodes, V). When set, no grid is solved: the
  /// drops and branch currents come from these voltages ("Load current
  /// sources": node voltages are read directly from the job).
  std::vector<Waveform> node_volts;
};

struct AnalysisSettings {
  bool dynamic = false;
  std::optional<double> t1;    // the window; nullopt: the loads' first sample
  std::optional<double> t2;    // nullopt: the loads' last sample
  std::optional<double> step;  // dynamic: a fixed step h instead of the samples
  Integration method = Integration::backward_euler;
  SolverOptions solver;
  Limits limits;
  /// Keep each node's drop at every time point of a dynamic run, for the
  /// run's series file (Q-RELIABILITY-41).
  bool keep_series = false;
  /// For the REL-IR-010 locations: the analysed cell and its scale.
  std::string cell;
  double um_per_unit = 1.0;
};

/// One device's attachment drop on a net (its worst load point).
struct DeviceDrop {
  std::string device;
  std::size_t node = 0;
  double drop_v = 0.0;
  bool violation = false;
};

struct SupplyResult {
  std::string net;
  Polarity polarity = Polarity::power;
  double volts = 0.0;
  double budget_v = 0.0;
  Method method = Method::cholesky;
  /// Added in R3: false for a `cosim` net (no grid solve; `method` unused).
  bool solved = true;
  /// Per node: the drop in V (dynamic: the maximum over the window) and the
  /// time it first occurs (static: t1); NaN for floating nodes.
  std::vector<double> drop;
  std::vector<double> drop_time;
  /// The time points of a dynamic run (static: empty).
  std::vector<double> times;
  /// Per resistor of the network (network order): the branch current in A,
  /// positive from a to b: one value (static) or one per time point.
  std::vector<std::vector<double>> branch;
  /// Per node: the drop at each time point (NaN for a floating node); empty
  /// unless AnalysisSettings::keep_series and the run is dynamic.
  std::vector<std::vector<double>> drop_series;
  std::vector<DeviceDrop> devices;  // sorted by device name
  // The summary of "Drop budget and violations".
  double max_drop_v = 0.0;
  std::optional<std::size_t> max_node;
  double mean_load_drop_v = 0.0;
  double total_current_a = 0.0;
  std::size_t violations = 0;
};

struct IrResult {
  std::vector<SupplyResult> supplies;  // in input order
  bool estimated = false;
};

/// Solves every net (REL-IR-002, -003, -005, -020 from the solver;
/// REL-LIMIT-007 for a dynamic run of more time points than the limit,
/// before solving), then applies the budgets: the default is 5 % (static)
/// or 10 % (dynamic) of |V_nom| for a power net and of the largest |V_nom|
/// of the run's power supplies for a ground net. Emits REL-IR-010 per
/// violating device (drop descending, then device name, over the whole
/// run) and one REL-IR-011 summary per supply.
[[nodiscard]] diag::Outcome<IrResult> analyse(const std::vector<NetInput>& nets, const AnalysisSettings& settings,
                                              diag::DiagnosticSink& sink);

/// The time points of a dynamic run: the samples of the loads (and, since
/// R3, of the co-simulated node voltages) inside [t1, t2] plus t1 and t2,
/// or t1, t1 + h, ... t2 with a fixed step.
[[nodiscard]] std::vector<double> time_points(const std::vector<NetInput>& nets, const AnalysisSettings& settings);

/// Decimates a series to at most `max_samples` points by keeping each
/// interval's minimum and maximum (in time order), for the overlay
/// dataset of "Dynamic analysis".
[[nodiscard]] std::vector<std::size_t> decimate_min_max(const std::vector<double>& values, std::size_t max_samples);

}  // namespace hefesto::reliability
