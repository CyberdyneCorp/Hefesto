// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// overlay::Dataset: a plugin overlay dataset (capability plugin-api,
// Requirements "Overlays", "Plugin input limits"; openspec/changes/
// m13-plugins design D18, D20). The plugin writes it as an hf_value
// property list:
//
//   ["dataset" "id" S "name" S "unit" S "kind" KIND "range" [MIN MAX]
//    "colour-map" MAP "cell" S "times" [T ...] "items" [ITEM ...]]
//
// KIND and its ITEMs (coordinates are INTs in internal units):
//   "region-scalars"  [[X0 Y0 X1 Y1] VALUE]  a rectangle, or
//                     [[X Y X Y X Y ...] VALUE]  a polygon of 3 or more vertices
//   "markers"         [[X Y] LABEL] a point, or [[X0 Y0 X1 Y1] LABEL] a rectangle
//   "edges"           [[X0 Y0 X1 Y1] VALUE]  from (X0, Y0) to (X1, Y1)
//   "net-scalars"     [NET VALUE]
//
// VALUE is a number; with `times` it is a list of one number per time step.
// A non-finite value is "no data" (drawn in the host's no-data colour). MAP
// is a name of the host palette set (palette_names(): the colour maps of
// view3d/overlay, "heat" and "diverging"). `cell` is required except for
// net scalars. `times` is optional, finite and strictly increasing; the
// host's time cursor selects the sample. The range is finite with
// MIN <= MAX. `id` names the dataset within the plugin (publishing the same
// id again replaces it).
//
// Datasets are data for the host to draw; they never modify the layout and
// are never written into cells (PLUGIN-OVL-01). Every cap is identical with
// magic-compat ON and OFF. Malformed datasets are PLUGIN-OVL-001
// (HF_E_INVALID_ARG), datasets past a cap PLUGIN-OVL-002 (HF_E_LIMIT).
//
// Owner: OVERLAY (openspec/changes/m13-plugins design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin.h"

namespace hefesto::plugin::overlay {

// "Plugin input limits": overlays per plugin (PLUGIN-REG-004 past it).
inline constexpr std::size_t kMaxDatasetsPerPlugin = 64;
// Q-PLUGIN-62 (input caps, pre-approved with the recommended value).
inline constexpr std::size_t kMaxPoints = std::size_t{1} << 22;  // geometry points per dataset; a net counts one
inline constexpr std::size_t kMaxPolygonVertices = 4096;
inline constexpr std::size_t kMaxTimeSteps = 1024;
inline constexpr std::size_t kMaxSamples = std::size_t{1} << 24;  // items * max(1, time steps)
inline constexpr std::size_t kMaxText = 4 * 1024;                 // every string

enum class Kind : std::uint8_t { region_scalars, markers, edges, net_scalars };

/// "region-scalars", "markers", "edges", "net-scalars".
[[nodiscard]] std::string_view kind_id(Kind kind) noexcept;
[[nodiscard]] std::optional<Kind> parse_kind(std::string_view id) noexcept;

/// The colour-map names of the host palette set, in its order.
[[nodiscard]] std::vector<std::string> palette_names();

struct Point {
  std::int64_t x = 0;
  std::int64_t y = 0;
  friend bool operator==(const Point&, const Point&) = default;
};

struct Item {
  /// region scalars: a rectangle (two corners, `rect`) or a polygon;
  /// markers: a point or a rectangle (`rect`); edges: the two ends;
  /// net scalars: empty.
  std::vector<Point> geometry;
  bool rect = false;
  std::string label;           // markers: the label; net scalars: the net
  std::vector<double> values;  // one per time step (one without times); markers: none
};

struct Dataset {
  std::string id;
  std::string name;
  std::string unit;
  Kind kind = Kind::region_scalars;
  double min = 0.0;
  double max = 0.0;
  std::string colour_map;
  std::string cell;            // empty for net scalars without a cell
  std::vector<double> times;   // empty: not a time series
  std::vector<Item> items;
};

/// Reads and validates a dataset written by a plugin (`value` borrows the
/// plugin's memory). PLUGIN-OVL-001 or -002 on refusal.
[[nodiscard]] hefesto::diag::Outcome<Dataset> read_dataset(const hf_value* value);

}  // namespace hefesto::plugin::overlay
