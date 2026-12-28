// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Redistribution of device-terminal currents over a signal net's analysis
// network (capability reliability-em-check, "Branch current sources",
// Q-RELIABILITY-10; design D9): per sample, the injections and the charging
// currents -C_n·dV/dt are solved on the Laplacian with the origin node
// grounded, using the SOLVER module; REL-EM-004 once per net.
//
// Owner: EM.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/em/em.hpp"
#include "hefesto/reliability/store/format.hpp"

namespace hefesto::reliability {

namespace {

Grid laplacian(const AnalysisNetwork& network, std::size_t origin) {
  Grid g;
  g.net = network.net;
  for (const AnalysisNode& n : network.nodes) {
    g.node_names.push_back(n.name);
    g.positions.push_back(GridPoint{n.x_um, n.y_um});
  }
  for (const AnalysisResistor& r : network.resistors) {
    g.resistors.push_back(GridResistor{r.a, r.b, r.ohms});
  }
  g.sources.push_back(GridSource{origin, 0.0, 0.0});
  return g;
}

/// The node injections of one sample (A into the net) and the imbalance
/// ratio |Σ| / max |injection|.
std::vector<double> injections(const std::vector<double>& node_cap, const RedistributionSample& s, std::size_t nodes,
                               double& imbalance) {
  std::vector<double> inj(nodes, 0.0);
  double sum = 0.0;
  double largest = 0.0;
  for (std::size_t n = 0; n < nodes; ++n) {
    const double device = n < s.injection_a.size() ? s.injection_a[n] : 0.0;
    const double cap = n < node_cap.size() ? node_cap[n] : 0.0;
    inj[n] = device - cap * s.dvdt;
    sum += inj[n];
    largest = std::max(largest, std::abs(inj[n]));
  }
  imbalance = largest > 0.0 ? std::abs(sum) / largest : 0.0;
  return inj;
}

}  // namespace

diag::Outcome<std::vector<Waveform>> redistribute(const AnalysisNetwork& network, const std::vector<double>& node_cap,
                                                  std::size_t origin, const std::vector<double>& times,
                                                  const std::vector<RedistributionSample>& samples,
                                                  const SolverOptions& options, diag::DiagnosticSink& sink) {
  const Grid grid = laplacian(network, origin);
  std::vector<Waveform> out(network.resistors.size());
  for (Waveform& w : out) {
    if (times.size() > 1) {
      w.t = times;
    }
  }
  double worst = 0.0;
  for (const RedistributionSample& s : samples) {
    double imbalance = 0.0;
    std::vector<double> loads = injections(node_cap, s, network.nodes.size(), imbalance);
    worst = std::max(worst, imbalance);
    for (double& l : loads) {
      l = -l;  // a load flows out of the grid; an injection flows into the net
    }
    diag::NullSink quiet;  // the solver's REL-IR-003 is not this run's diagnostic
    auto solved = solve_static(grid, loads, options, quiet);
    if (!solved.ok()) {
      return solved.error();
    }
    const std::vector<double>& v = solved.value().v;
    for (std::size_t k = 0; k < network.resistors.size(); ++k) {
      const AnalysisResistor& r = network.resistors[k];
      out[k].i.push_back(r.ohms > 0.0 ? (v[r.a] - v[r.b]) / r.ohms : std::nan(""));
    }
  }
  if (worst > 0.01) {
    sink.emit(diag::make_native(codes::kEmImbalance, "net " + network.net +
                                                         ": the redistributed currents do not balance (imbalance " +
                                                         format_f4(worst * 100.0) +
                                                         " % of the largest injection); it is assigned to the origin"));
  }
  return out;
}

}  // namespace hefesto::reliability
