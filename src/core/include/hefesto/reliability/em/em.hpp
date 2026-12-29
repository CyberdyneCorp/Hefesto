// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The EM check (capability reliability-em-check; design D4, D9): items of
// an analysis network ("Check scope and items"), branch current sources
// and redistribution ("Branch current sources", REL-EM-004), exact
// piecewise-linear metrics ("Current metrics", REL-EM-002), limit
// comparison ("Limit comparison"), grouping ("Violation grouping and
// diagnostics", REL-EM-010/011/020/021) and the report rows ("EM report
// file", "Modelling limitations"). Pure: no session, no files (design
// "Area contracts").
//
// Units: A in waveforms, mA in metrics and reports, µm, s.
//
// Owner: EM.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/reliability/common.hpp"
#include "hefesto/reliability/ir/loads.hpp"
#include "hefesto/reliability/network/network.hpp"
#include "hefesto/reliability/rules/rules.hpp"
#include "hefesto/reliability/solver/solver.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::reliability {

/// A fill type of the technology: a type whose name contains `fill` (any
/// case), as the metal and via fill types of the bundled PDKs' Magic
/// technologies are named ("Resistor-terminal and fill types",
/// Q-RELIABILITY-34). Fill belongs to no net's analysis network.
[[nodiscard]] bool is_fill_type(const tech::Technology& technology, tech::TileType type);

/// One EM item: a wire (non-contact tile resistor) or a cut (contact
/// resistor) of an analysis network.
struct EmItem {
  std::size_t index = 0;     // k of `R<k>`: the canonical resistor order
  std::size_t resistor = 0;  // into AnalysisNetwork::resistors
  std::string net;
  tech::TileType type = 0;
  bool cut = false;
  double width_um = 0.0;   // wires
  double length_um = 0.0;  // wires: rectangle area / width
  std::int32_t cuts = 0;   // cuts: nx·ny
  std::optional<RectUm> rect;
  std::size_t a = 0;
  std::size_t b = 0;
  bool no_resistance = false;  // a contact of resistance 0: `unchecked`, reason `no-resistance`
};

/// The items of a network in canonical order (fill types excluded).
[[nodiscard]] std::vector<EmItem> build_items(const AnalysisNetwork& network, const tech::Technology& technology);

/// The metrics of "Current metrics", in mA.
struct Metrics {
  double avg = 0.0;
  double absavg = 0.0;
  double rms = 0.0;
  double peak = 0.0;
  double peakdir = 0.0;
  Direction direction = Direction::uni;

  [[nodiscard]] double value(Metric metric) const noexcept;
};

/// The metrics of a branch current (A) over [t0, tN] (nullopt: the
/// waveform's ends), with interpolated end samples. A constant waveform
/// gives |I| for every metric and `uni`. T = 0 with more than one sample
/// fails with REL-EM-002.
[[nodiscard]] diag::Outcome<Metrics> compute_metrics(const Waveform& current_a, std::optional<double> t0 = std::nullopt,
                                                     std::optional<double> tn = std::nullopt);

enum class ItemStatus : std::uint8_t { pass, warn, fail, unchecked };

[[nodiscard]] std::string_view to_string(ItemStatus status) noexcept;

struct MetricCheck {
  Metric metric = Metric::avg;
  double value_ma = 0.0;  // per cut for cuts
  double limit_ma = 0.0;
  double ratio = 0.0;
  ItemStatus status = ItemStatus::pass;
  std::string rule_id;
  double temp_c = 0.0;  // the analysis temperature of the lookup
};

struct ItemCheck {
  std::vector<MetricCheck> metrics;  // the metrics that have a limit, in metric order
  ItemStatus status = ItemStatus::unchecked;
  std::string reason;  // unchecked: `no-resistance`, `no-rules`, `no-rule`, `above-table`, `width-adjust`
  std::optional<Direction> direction;  // nullopt: no current (no-resistance)

  [[nodiscard]] const MetricCheck* worst() const noexcept;
};

/// "Limit comparison" for one item: each metric's limit (cuts: kind `via`
/// first, then `contact`), ratio = value / limit, `fail` above 1, `warn`
/// above `warn_ratio`, else `pass`; the item status is the worst, or
/// `unchecked` with the reason when no metric had a limit. `temp_c`
/// nullopt: the rule file's default temperature.
[[nodiscard]] ItemCheck check_item(const EmItem& item, const Metrics& metrics, const RuleSet& rules,
                                   std::optional<double> temp_c, double warn_ratio, diag::DiagnosticSink& sink);
/// The check of an item without a current (`no-resistance`).
[[nodiscard]] ItemCheck unchecked_item(std::string reason);

/// How a net's branch currents were obtained ("Branch current sources").
enum class CurrentSource : std::uint8_t { irdrop, cosim, redistribute };

[[nodiscard]] std::string_view to_string(CurrentSource source) noexcept;

/// The default source of a net (Q-RELIABILITY-10): `requested` when given;
/// else `irdrop` for a supply net; else `cosim` when a co-simulation job
/// holds the net's analysis network, otherwise `redistribute`.
[[nodiscard]] CurrentSource choose_source(bool supply_net, std::optional<CurrentSource> requested,
                                          bool cosim_available) noexcept;

/// Redistribution input for one net at one time sample.
struct RedistributionSample {
  /// Per node: the device-terminal current flowing into the net (A).
  std::vector<double> injection_a;
  double dvdt = 0.0;  // the net voltage's derivative (V/s)
};

/// "Redistribution": for each sample, each node gets its injection and
/// -C_n·dV/dt; the Laplacian is solved with node `origin` grounded and the
/// imbalance assigned to it (warning REL-EM-004 once per net when it is
/// above 1 % of the largest injection magnitude). Returns per resistor the
/// branch current waveform (A, a to b) on `times`.
[[nodiscard]] diag::Outcome<std::vector<Waveform>> redistribute(const AnalysisNetwork& network,
                                                                const std::vector<double>& node_cap,
                                                                std::size_t origin, const std::vector<double>& times,
                                                                const std::vector<RedistributionSample>& samples,
                                                                const SolverOptions& options,
                                                                diag::DiagnosticSink& sink);

/// The central difference of a sampled voltage (one-sided at the ends).
[[nodiscard]] std::vector<double> derivative(const std::vector<double>& t, const std::vector<double>& v);

/// Branch currents from node voltages (a `cosim` job): (V(a) - V(b)) / R per
/// resistor, NaN for R = 0.
[[nodiscard]] std::vector<Waveform> branch_currents(const AnalysisNetwork& network, const std::vector<double>& times,
                                                    const std::vector<std::vector<double>>& node_volts);

/// One checked item with its net's source qualifiers, for the report.
struct ItemResult {
  EmItem item;
  ItemCheck check;
  CurrentSource source = CurrentSource::irdrop;
  bool approximate = false;
  bool estimated = false;
};

/// "Violation grouping and diagnostics": REL-EM-010/011 for failing groups,
/// REL-EM-020/021 for warning groups, ordered by worst ratio (descending),
/// net, bounding-box lower-left y, then x. Locations are in `cell` at
/// internal units (`um_per_unit`).
[[nodiscard]] std::vector<diag::Diagnostic> group_diagnostics(const std::vector<ItemResult>& results,
                                                              const tech::Technology& technology,
                                                              std::string_view cell, double um_per_unit);

/// `em-items.csv` ("EM report file"): the header, then one row per (item,
/// metric with a limit) and one per unchecked item (metric `-`, the reason
/// in `rule_id`), sorted by ratio descending (unchecked last), net, item
/// index, metric order.
[[nodiscard]] std::string render_em_csv(const std::vector<ItemResult>& results, const tech::Technology& technology);

/// The five entries of "Modelling limitations".
[[nodiscard]] const std::vector<std::string>& em_limitations();

}  // namespace hefesto::reliability
