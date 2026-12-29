// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Load currents of an IR-drop run (capability reliability-ir-drop, "Load
// current sources", "Static analysis", "Reliability input limits"; design
// D8): `sim` (the device-current map's vectors of a stored job,
// REL-IR-004), `estimate` (a total per supply, MOSFETs by W ratio),
// `table` (a `device,current_A` file with its limits, REL-LIMIT-003,
// REL-IR-007), and the window average. A load current is positive when it
// flows from the grid into the device. Pure: no session, no files.
//
// Owner: IR.

#pragma once

#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/reliability/common.hpp"
#include "hefesto/reliability/devcur/devcur.hpp"
#include "hefesto/reliability/ir/supply.hpp"
#include "hefesto/reliability/network/network.hpp"
#include "hefesto/sim/engine/engine.hpp"

namespace hefesto::reliability {

/// A current waveform in A: samples at `t` (s), or one value with `t`
/// empty (an `op` job, `estimate`, `table`).
struct Waveform {
  std::vector<double> t;
  std::vector<double> i;

  [[nodiscard]] bool constant() const noexcept { return t.empty(); }
  /// The value at time `at`: linear interpolation, held at the ends.
  [[nodiscard]] double at(double time) const noexcept;
};

/// "Window average": (1/(t2-t1)) ∫ i dt by the trapezoidal rule over the
/// samples inside [t1, t2] with interpolated end values. A constant
/// waveform, or t2 <= t1, gives the value at t1.
[[nodiscard]] double window_average(const Waveform& w, double t1, double t2) noexcept;

/// The loads of one network, one waveform per load point, and whether they
/// are `estimated`.
struct NetLoads {
  std::vector<Waveform> per_load;
  bool estimated = false;
};

/// `sim`: each load point's current is the sum over its terminals of
/// sign × the map's vector of its device (`prefix` + lower-case instance
/// name, `xdut.` for a layout DUT). Black-box points carry no current
/// (Q-RELIABILITY-7: sinks without a device current). Missing vectors fail
/// with REL-IR-004 listing up to 20 device names, the total count and the
/// hint `enable "save currents" and run again`. `vectors` is the job's
/// plot; its scale vector named `time` gives the sample times (none: an
/// `op` job, one value).
[[nodiscard]] diag::Outcome<NetLoads> sim_loads(const AnalysisNetwork& network, const DeviceCurrentMap& map,
                                                const std::vector<sim::Vector>& vectors,
                                                std::string_view prefix = "xdut.");

/// `estimate`: `total_a` over the load points: with n devices of which m
/// are MOSFETs (width > 0), each MOSFET gets total·(m/n)·W/ΣW and each
/// other device total/n; a device's share is split equally over its load
/// points. On a ground net the currents are negative (the return current).
[[nodiscard]] NetLoads estimate_loads(const AnalysisNetwork& network, double total_a, Polarity polarity);

/// A parsed current table: device instance name -> current in A.
using CurrentTable = std::map<std::string, double, std::less<>>;

/// Reads a `device,current_A` CSV (a header row, then one row per device):
/// REL-LIMIT-003 above the byte or row limit (nothing is used), REL-IR-007
/// for a malformed row. `name` labels diagnostics.
[[nodiscard]] diag::Outcome<CurrentTable> parse_current_table(std::string_view text, std::string_view name,
                                                              const Limits& limits = {});

/// `table`: each device's current (rows whose device has no load point are
/// ignored) split equally over the device's load points.
[[nodiscard]] NetLoads table_loads(const AnalysisNetwork& network, const CurrentTable& table);

}  // namespace hefesto::reliability
