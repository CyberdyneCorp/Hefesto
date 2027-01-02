// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The stored CSV files of a reliability run, read back for the views
// (capability reliability-visualization, "Overlay datasets", "Violation
// browser"; openspec/changes/m10-reliability design D12, Q-RELIABILITY-27):
// the one reader every view uses. Values are the files' values; nothing is
// recomputed. At most Limits::run_file_rows rows per file are read
// (REL-LIMIT-008, a warning, when there are more); a malformed row makes the
// file unreadable (REL-VIS-003 with its line number).
//
// Owner: VIS.

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/common.hpp"
#include "hefesto/reliability/ir/loads.hpp"
#include "hefesto/reliability/network/network.hpp"
#include "hefesto/reliability/store/store.hpp"

namespace hefesto::reliability {

/// A row of `irdrop-nodes.csv`.
struct NodeRow {
  std::string net;
  std::string node;
  double x_um = 0.0;
  double y_um = 0.0;
  std::string layer;
  double drop_v = 0.0;
  double time_s = 0.0;
};

/// A row of `irdrop-devices.csv`.
struct DeviceRow {
  std::string net;
  std::string device;
  std::string node;
  std::optional<double> drop_v;  // nullopt: the device's node is floating
  double budget_v = 0.0;
  bool violation = false;
};

/// A row of `geometry.csv`.
struct GeometryRow {
  std::string net;
  std::string item;  // `R<k>`
  bool cut = false;
  std::string layer;
  RectUm rect;
  std::string node_a;
  std::string node_b;
};

/// A row of `em-items.csv`: one (item, metric), or an unchecked item.
struct EmRow {
  std::string net;
  std::string item;
  bool cut = false;
  std::string layer;
  RectUm rect;                     // zero-sized when the item has no rectangle
  bool has_rect = false;
  std::optional<double> width_um;  // wires
  std::optional<double> cuts;      // cuts
  std::string direction;
  std::string metric;  // `-`: unchecked
  std::optional<double> value_ma;
  std::optional<double> limit_ma;
  std::optional<double> ratio;
  std::string status;   // `pass`, `warn`, `fail`, `unchecked`
  std::string rule_id;  // unchecked: the reason
  std::optional<double> temp_c;
  std::string source;
};

/// A row of `irdrop-branches.csv`.
struct BranchRow {
  std::string net;
  std::string item;
  double current_a = 0.0;  // from node_a to node_b
};

/// One series of `irdrop-series.csv` or `em-series.csv`.
struct StoredSeries {
  std::string net;
  bool node = false;  // a node's drop (V), else an item's current (A)
  std::string name;
  Waveform values;  // times never decrease
};

/// The rows of one file; `truncated`: the file has more than the limit.
template <typename Row>
struct Rows {
  std::vector<Row> rows;
  bool truncated = false;
};

[[nodiscard]] diag::Outcome<Rows<NodeRow>> parse_nodes_csv(std::string_view text, const Limits& limits = {});
[[nodiscard]] diag::Outcome<Rows<DeviceRow>> parse_devices_csv(std::string_view text, const Limits& limits = {});
[[nodiscard]] diag::Outcome<Rows<GeometryRow>> parse_geometry_csv(std::string_view text, const Limits& limits = {});
[[nodiscard]] diag::Outcome<Rows<EmRow>> parse_em_items_csv(std::string_view text, const Limits& limits = {});

[[nodiscard]] diag::Outcome<Rows<BranchRow>> parse_branches_csv(std::string_view text, const Limits& limits = {});
/// The series of a series file; the row limit counts samples. A series whose
/// samples are not together or go back in time is malformed.
[[nodiscard]] diag::Outcome<Rows<StoredSeries>> parse_series_csv(std::string_view text, const Limits& limits = {});

/// A stored run with the rows of its files (IR: nodes, devices, geometry;
/// EM: em, geometry), in file order.
struct RunData {
  StoredRun run;
  std::vector<NodeRow> nodes;
  std::vector<DeviceRow> devices;
  std::vector<GeometryRow> geometry;
  std::vector<EmRow> em;
  /// Q-RELIABILITY-41. nullopt: the run does not store them (a run made
  /// before the files existed, a static run, too many series for the limit).
  std::optional<std::vector<BranchRow>> branches;
  std::optional<std::vector<StoredSeries>> series;
  bool truncated = false;
  /// The staleness of the run now (run_is_stale); the caller sets it. The
  /// flag run.json stored is the initial value.
  bool stale = false;
};

/// Reads every CSV file of `run`. REL-VIS-003 when one is missing or
/// malformed; REL-LIMIT-008 to `sink` for each file cut at the row limit.
[[nodiscard]] diag::Outcome<RunData> load_run_data(platform::FileSystem& files, StoredRun run,
                                                   diag::DiagnosticSink& sink, const Limits& limits = {});

/// Reads only the branch currents and the series of `data.run` into `data`
/// (load_run_data does it too). A file run.json declares and the folder
/// lacks is REL-VIS-003; one it does not declare is not stored.
[[nodiscard]] diag::Status load_currents(platform::FileSystem& files, RunData& data, diag::DiagnosticSink& sink,
                                         const Limits& limits = {});

/// `estimated`, `approximate`, `estimated, approximate` or empty.
[[nodiscard]] std::string qualifier_of(const StoredRun& run);

}  // namespace hefesto::reliability
