// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Measurements, specifications and statistics (openspec/changes/
// m9-lvs-simulation design.md D15, "Area contracts" SIMMEAS; capability
// simulation-measurements-and-statistics). All arithmetic is binary64 and
// sums run in point-index order with Neumaier compensation, so the results
// are the same on every platform and for any worker count.
//
// M9 R10 (task 15.4), additive to the scaffold contract:
//   - Measurement, parse_measurement, measure: "Measurement definitions"
//     (the waveform kinds of simulation-analyses-and-results plus min_at,
//     max_at, pp, integ, deriv_at, falltime, when, op and the AC kinds);
//   - expressions (meas/expr.hpp), `.meas` import (meas/import.hpp),
//     statistics, yield, capability, histograms and correlation
//     (meas/stats.hpp), exports (meas/export.hpp);
//   - evaluate_point: every measurement of a testbench on one job's plots,
//     expressions after the measurements they name, with the debug-build
//     `.meas` cross-check (Q-SIMADV-10).
//
// Owner: SIMMEAS.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/sim/engine/job.hpp"
#include "hefesto/sim/result/result_store.hpp"

namespace hefesto::sim {

struct MeasDefinition {
  std::string name;
  std::string expression;
};

struct MeasSet {
  std::vector<MeasDefinition> definitions;
  std::vector<JobId> jobs;  // the jobs to measure, in point-index order
};

/// One row per job, one column per definition; nullopt = no result.
struct MeasTable {
  std::vector<std::string> columns;
  std::vector<std::vector<std::optional<double>>> rows;
};

struct SpecLimit {
  std::string measurement;
  std::optional<double> min;
  std::optional<double> max;
};

struct Specs {
  std::vector<SpecLimit> limits;
};

struct ColumnStatistics {
  std::string measurement;
  double mean = 0.0;
  double stddev = 0.0;
  double min = 0.0;
  double max = 0.0;
  std::optional<double> yield;  // with a spec
  std::optional<double> cpk;    // with a two-sided spec
};

struct StatsReport {
  std::vector<ColumnStatistics> columns;
};

/// Reads `<root>/<job>/result.raw` of every job and evaluates every
/// definition on it. A definition's `expression` is either `meas add`
/// syntax after the name (`tran max v(out) -from 1n`) or an expression.
[[nodiscard]] diag::Outcome<MeasTable> evaluate_measurements(const ResultStore& store, const MeasSet& set);
/// Per column: mean, standard deviation (0 below two values), min, max,
/// and with a limit yield (and Cpk).
[[nodiscard]] diag::Outcome<StatsReport> statistics(const MeasTable& table, const Specs& specs);

// --- Added in M9 R10 (task 15.4) ---

/// Crafted-input limits (decision row R10-SIM-1, standing rule).
inline constexpr std::size_t kMaxMeasurements = 10'000;        // per testbench
inline constexpr std::size_t kMaxExpressionBytes = 4096;       // one expression's text
inline constexpr std::size_t kMaxExpressionDepth = 64;         // nesting of parentheses, unary signs, calls
inline constexpr std::size_t kMaxImportedStatements = 10'000;  // `.meas` statements per deck
inline constexpr std::size_t kMaxHistogramBins = 1000;         // "Histograms"

enum class MeasKind : std::uint8_t {
  value_at,
  min,
  max,
  avg,
  rms,
  cross,
  delay,
  risetime,
  op,
  min_at,
  max_at,
  pp,
  integ,
  deriv_at,
  falltime,
  when,
  dcgain,
  ugbw,
  bw3db,
  phase_margin,
  gain_margin,
  expression,
};

[[nodiscard]] std::string_view meas_kind_name(MeasKind kind) noexcept;
[[nodiscard]] std::optional<MeasKind> meas_kind(std::string_view name) noexcept;

/// A crossing: `level` in direction `dir` (+1 rise, -1 fall, 0 either), the
/// `k`-th one or the last, ignoring crossings at x < `td`.
struct CrossSpec {
  std::string vector;  // empty: the measurement's vector
  double level = 0.0;
  int dir = 0;
  std::uint32_t k = 1;
  bool last = false;
  std::optional<double> td;
  friend bool operator==(const CrossSpec&, const CrossSpec&) = default;  // M9 R13
};

struct Measurement {
  std::string name;
  MeasKind kind = MeasKind::max;
  std::string plot = "tran";   // the analysis kind: op, dc, ac, tran, noise
  std::size_t occurrence = 1;  // `tran#2`
  std::string vector;          // the measured vector (delay: unused, see trig/targ)
  std::optional<double> from;  // window
  std::optional<double> to;
  std::optional<double> at;           // value_at, deriv_at
  std::optional<CrossSpec> at_when;   // value_at at a `when` crossing (FIND ... WHEN)
  CrossSpec trig;                     // cross, when, delay's trigger
  CrossSpec targ;                     // delay's target
  double lo = 0.0;                    // risetime, falltime
  double hi = 0.0;
  double f_lo = 0.1;
  double f_hi = 0.9;
  std::string expression;  // MeasKind::expression
  bool imported = false;   // from a `.meas` statement (re-imported with the deck)
  /// The cross-check tolerance: relative, with an absolute floor of 1e-15
  /// (R10-SIM-4: default 1e-3).
  double tolerance = 1e-3;
  friend bool operator==(const Measurement&, const Measurement&) = default;  // M9 R13
};

/// A measurement's result: a value, or "no value" with the reason.
struct MeasValue {
  std::optional<double> value;
  std::string reason;
};

/// Whether `name` can name a measurement: `[A-Za-z_][A-Za-z0-9_]*` and not a
/// function name of "Measurement expressions".
[[nodiscard]] bool is_measurement_name(std::string_view name) noexcept;

/// `meas add` syntax: `<name> <plot> <kind> <vector> <args...> [-from <a>]
/// [-to <b>] [-td <t>]` (SIM-MEAS-001 when malformed). Arguments by kind:
/// value_at and deriv_at `<x0>`; cross `<level> <k|last> <dir>`; when
/// `<level> <dir> <k|last>`; delay `<level> <k|last> <dir> <target vector>
/// <level> <k|last> <dir>`; risetime and falltime `<lo> <hi> [<f_lo>
/// <f_hi>]`; `op` takes the vector only (plot op); the others none.
[[nodiscard]] diag::Outcome<Measurement> parse_measurement(const std::vector<std::string>& words);

/// The `meas list` text of `m`: the words parse_measurement reads back
/// (an expression measurement: `<name> = <expression>`).
[[nodiscard]] std::string measurement_text(const Measurement& m);

/// The plots of one job: the plot name (`tran1`, `ac1`, ...) gives the
/// analysis kind; the first vector is the scale (an `op` plot needs none).
using Plots = std::vector<Plot>;

/// One non-expression measurement on `plots`.
[[nodiscard]] MeasValue measure(const Plots& plots, const Measurement& m);

/// The vectors a measurement reads (for the `measured` retention mode).
[[nodiscard]] std::vector<std::string> referenced_vectors(const Measurement& m);

/// Values of the point's dimensions (`temp`, `supply`, parameter names,
/// `mc`), by lower-case name.
using DimensionValues = std::map<std::string, double>;

/// Checks a testbench's measurement list: names valid and unique
/// case-insensitively, expressions parse, name only known measurements or
/// `dimensions`, and no cycle (SIM-MEAS-001..004).
[[nodiscard]] diag::Status check_measurements(const std::vector<Measurement>& list,
                                              const std::vector<std::string>& dimensions = {});

/// Every measurement of `list` on one job, in list order; an expression
/// after the measurements it names. `ngspice_log` (the job log) feeds the
/// debug-build cross-check, whose warnings go to `warnings`.
[[nodiscard]] std::vector<MeasValue> evaluate_point(const std::vector<Measurement>& list, const Plots& plots,
                                                    const DimensionValues& dimensions = {},
                                                    const std::vector<std::string>& ngspice_log = {},
                                                    std::vector<diag::Diagnostic>* warnings = nullptr);

/// True in builds that run the `.meas` cross-check ("ngspice measure
/// cross-check in debug builds"): debug builds only.
#if defined(NDEBUG)
inline constexpr bool kMeasCrossCheck = false;
#else
inline constexpr bool kMeasCrossCheck = true;
#endif

/// The values ngspice printed for its `.meas` statements: log lines
/// `<name> = <number> ...` (names lower-cased).
[[nodiscard]] std::map<std::string, double> ngspice_measure_values(const std::vector<std::string>& log);

/// The cross-check of one measurement: the warning SIM-MEAS-008 when both
/// values exist and differ by more than the tolerance.
[[nodiscard]] std::optional<diag::Diagnostic> cross_check(const Measurement& m, const MeasValue& hefesto,
                                                          std::optional<double> ngspice);

/// The plots of one job's vectors (one plot named after its scale).
[[nodiscard]] Plots plots_of(const std::vector<Vector>& vectors);

}  // namespace hefesto::sim
