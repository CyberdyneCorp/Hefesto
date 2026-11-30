// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Overlay datasets and color maps (P3; hefesto-3d-visualization "Parasitic
// and field overlays"; openspec/changes/m10-3d-view/design.md D16).
// Datasets are read, never recomputed: node and coupling capacitance from
// M7's `.ext` data, resistance networks from `extresist-*` output, currents
// and voltages from M9 results, IR drop and EM from
// `reliability-visualization`. Each is mapped onto pickable geometry through
// the net tiles of `connect` and the node positions of the extraction data;
// color maps and legends are the design system's.
//
// Color maps (round 7, task 15.1). The design system has no data-viz ramp
// token yet, so the maps follow the specs that name them:
// - heat_map(): the perceptually uniform sequential map that
//   reliability-visualization "2D heat map" asks for (viridis-like; the nine
//   stops are matplotlib's viridis at 0, 1/8, ..., 1), which the 3D view
//   shares ("3D overlays": the legend and color map match the 2D heat map).
// - diverging_map(): the status tokens of hefesto-design-system (the forge
//   dark theme, src/shell/desktop/src/theme_tokens.cpp): `info` #5AA9F0,
//   `text_primary` #E8EAED as the neutral middle, `danger` #F0605D.
// - kNoDataColor: `text_tertiary` #8A919D, for a value that is not finite.
// - The em.ratio threshold bands (field.hpp) use `text_tertiary`, `warning`
//   #E5B13A and `danger`.
//
// Both magic-compat modes behave the same: overlays are native.
//
// Owner: SCAFFOLD (this header, M10 task 2.3); OVERLAY fills in
// src/core/src/view3d/overlay/ (design D3, section 15) and extended this
// header in round 7 (the scaffold names are kept).

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace hefesto::view3d::overlay {

/// What a dataset's values are keyed by.
enum class KeyKind : std::uint8_t { net, node, element };

/// The overlays of the 3D screen's overlay dropdown, in its order.
enum class OverlayKind : std::uint8_t {
  none,
  node_capacitance,
  coupling_capacitance,
  resistance_network,
  current_density,
  ir_drop,
  electromigration,
};

/// Every overlay kind in dropdown order (none first).
inline constexpr std::array<OverlayKind, 7> kOverlayKinds{
    OverlayKind::none,           OverlayKind::node_capacitance, OverlayKind::coupling_capacitance,
    OverlayKind::resistance_network, OverlayKind::current_density, OverlayKind::ir_drop,
    OverlayKind::electromigration,
};

/// The dropdown label: "None", "Capacitance heat map", "Coupling
/// capacitance", "Resistance network", "Current density", "IR drop",
/// "Electromigration".
[[nodiscard]] std::string_view overlay_label(OverlayKind kind) noexcept;

struct Value {
  std::string key;  // net, node or element name
  double value = 0.0;
};

/// E3 (approved under the standing crafted-input limit rule of 2026-11-25,
/// recommended value): at most 2^22 values per dataset, in both
/// magic-compat modes; the excess is dropped and Dataset::truncated set.
inline constexpr std::size_t kMaxDatasetValues = std::size_t{1} << 22;

struct Dataset {
  std::string name;   // e.g. "Node capacitance"
  std::string unit;   // e.g. "fF"
  KeyKind key_kind = KeyKind::net;
  std::vector<Value> values;
  double min = 0.0;   // the legend's range
  double max = 0.0;
  double threshold = 0.0;  // markers below it are filtered (coupling)
  /// reliability-visualization "Overlay datasets": the run the values come
  /// from (empty for extraction data) and its qualifier ("estimated",
  /// "approximate" or empty).
  std::string run_id;
  std::string qualifier;
  /// More than the cap of values were offered (add_value); the excess was
  /// dropped.
  bool truncated = false;
};

/// Appends a value unless the dataset already holds `cap` values, in which
/// case it is dropped, `truncated` is set and false is returned.
bool add_value(Dataset& dataset, std::string key, double value, std::size_t cap = kMaxDatasetValues);

/// Sets min and max to the range of the finite values (NaN and infinities
/// are ignored). False, with min = max = 0, when there is no finite value.
bool fit_range(Dataset& dataset);

/// Whether a value passes the dataset's threshold: |value| >= threshold
/// (a coupling capacitance may be negative); never for a non-finite value.
[[nodiscard]] bool passes_threshold(const Dataset& dataset, double value) noexcept;

/// An sRGB color, 8 bits per channel.
using Rgb = std::array<std::uint8_t, 3>;

struct ColorMap {
  std::string name;
  std::vector<Rgb> stops;  // evenly spaced from min to max
};

/// The color of a missing or non-finite value (`text_tertiary`).
inline constexpr Rgb kNoDataColor{0x8A, 0x91, 0x9D};

/// The sequential map (viridis-like, nine stops).
[[nodiscard]] ColorMap heat_map();

/// The diverging map (info, neutral, danger).
[[nodiscard]] ColorMap diverging_map();

/// The color of `value` on `map` over [min, max]: linear between the two
/// nearest stops, clamped to the end stops outside the range. A range with
/// min > max is used reversed; min == max gives the middle of the map. A
/// non-finite value, min or max, or a map without stops, gives
/// kNoDataColor; a map with one stop gives that stop.
[[nodiscard]] Rgb color_of(const ColorMap& map, double value, double min, double max);

}  // namespace hefesto::view3d::overlay
