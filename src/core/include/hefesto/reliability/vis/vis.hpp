// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Overlay datasets (capability reliability-visualization, "Overlay
// datasets"; openspec/changes/m10-reliability design D4, D12,
// Q-RELIABILITY-14, -27): the regions and values of one stored run, for the
// 2D heat map as they are and for the 3D view as FieldSets. Every value is
// one of the run's stored values in the dataset's unit; nothing is solved
// again.
//
//   - `ir.drop`: each wire resistor's rectangle cut at its midpoint across
//     the current direction, each half with the drop of the end node on its
//     side; a contact's rectangle with the drop of its first end node in
//     code-point order. Nodes without a stored drop are floating: not drawn.
//   - `em.ratio`: each item's worst ratio, or one metric's; `em.density`:
//     value / width of the wires; `em.cut`: the per-cut value of the cuts.
//     Items without the value asked for are drawn hatched (NaN).
//   - `ir.current`: each resistor's rectangle with its |branch current|. A
//     resistor without one (floating, or of zero resistance) is not drawn. A
//     run made before branch currents were stored (Q-RELIABILITY-41) has no
//     such dataset and says so.
//   - With DatasetOptions::time_s, `ir.drop` and `ir.current` of a run that
//     stores its series show the values at that time, interpolated linearly.
//
// Owner: VIS.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/common.hpp"
#include "hefesto/reliability/network/network.hpp"
#include "hefesto/reliability/vis/run_files.hpp"
#include "hefesto/view3d/overlay/field.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::reliability {

using view3d::overlay::FieldQuantity;

/// One drawn region.
struct Region {
  RectUm rect;
  std::string layer;
  std::string net;
  std::string key;     // the node (`ir.drop`) or `<net>/<item>`
  std::string item;    // `R<k>`: the item the rectangle came from
  double value = 0.0;  // in the dataset's unit; NaN: no value (hatched)
};

struct VisDataset {
  FieldQuantity quantity = FieldQuantity::ir_drop;
  std::string run_id;
  std::string unit;
  std::string qualifier;    // `estimated`, `approximate`, both or empty
  double warn_ratio = 0.8;  // em.ratio's r_warn, from run.json
  double min = 0.0;         // the range of the finite values
  double max = 0.0;
  std::vector<Region> regions;
  bool stale = false;
  bool truncated = false;  // a file was cut at the row limit
  std::optional<double> time_s;  // the time the values are for
  /// Why the dataset has no regions although the run's kind has the
  /// quantity; empty when it is available.
  std::string unavailable;
};

/// The metric shown by the EM datasets; empty: the item's worst ratio
/// (`em.density` and `em.cut` then show the value of that metric).
struct DatasetOptions {
  std::string metric;
  /// The time cursor (TimeCursor::value_time()); nullopt: the static value or
  /// the maximum over the window. Ignored by a run without stored series.
  std::optional<double> time_s = std::nullopt;
};

/// The datasets of the run's kind: `ir.drop` and `ir.current`, or
/// `em.ratio`, `em.density` and `em.cut`.
[[nodiscard]] std::vector<VisDataset> datasets(const RunData& data, const DatasetOptions& options = {});

/// `dataset` for the 3D view: the same values, the regions in internal units
/// (`um_per_unit`) and the layers as tile types of `technology`.
[[nodiscard]] view3d::overlay::FieldSet to_field_set(const VisDataset& dataset, const tech::Technology& technology,
                                                     double um_per_unit);

/// The value as the readouts show it: three significant digits and the
/// unit (`23.0 mV`), or `unchecked`.
[[nodiscard]] std::string readout(const VisDataset& dataset, double value);

/// The region at (x, y) µm that the heat map shows there: the one with the
/// highest value among those that contain the point (edges included); one
/// without a value only when there is no other. nullptr: none.
[[nodiscard]] const Region* region_at(const VisDataset& dataset, double x_um, double y_um);

/// `<net>/<item>`: an item's key in every view.
[[nodiscard]] std::string item_key(std::string_view net, std::string_view item);

}  // namespace hefesto::reliability
