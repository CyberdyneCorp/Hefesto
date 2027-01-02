// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The data-binding interface of the field overlays (hefesto-3d-
// visualization "Parasitic and field overlays": current density from an
// imported simulation result; reliability-visualization "Overlay datasets"
// and "3D overlays": ir.drop, ir.current, em.ratio, em.density, em.cut;
// openspec/changes/m10-3d-view/design.md D16, task 15.4).
//
// M9's simulation and reliability results are still landing, so this is
// the interface only: a FieldSource (implemented by M9 later) hands over a
// FieldSet of region-keyed samples (a root-coordinate rectangle, the tile
// type when the region is a tile, the item's key and its value) with the
// run id, unit and qualifier. field_dataset and field_scene show the
// values as given ("Values SHALL ... NOT be recomputed"): each sample is
// one prism over its region at its type's draw heights (the whole drawn
// stack when it has none), colored on heat_map() over the finite range,
// except em.ratio, which uses the fixed threshold bands of
// reliability-visualization "2D heat map" (ratio <= r_warn neutral
// `text_tertiary`, r_warn < ratio <= 1 `warning`, ratio > 1 `danger`; the
// intensity ramp within a band is left to the 2D heat map's owner). Its
// legend shows the same bands: the band color of the range's ends and a
// hard step at r_warn and at 1.0 where they fall inside the range
// (Legend::positions), so the legend at any value is ratio_color of it.
//
// Round 8 (task 15.4 binding): current density is colored by |value| over
// the range of |value| (a current has a direction; the value and its label
// keep the sign, as the coupling markers); a sample whose value is NaN has
// no value (kNoDataColor, never computed); FieldSet carries the time point
// and the counts of items without a value or a position, which the scene
// and legend notices report. A set may carry each sample's net
// (FieldSet::net_seeds, Q-MISC-119): its prisms then cover the net's
// conducting geometry inside the sample's area. The bindings are SimFieldSource
// (sim_field.hpp, M9 edge currents) and DatasetFieldSource
// (reliability_source.hpp, reliability-visualization datasets).
//
// Owner: OVERLAY (round 7, round 8).

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/view3d/overlay/geometry.hpp"
#include "hefesto/view3d/overlay/legend.hpp"
#include "hefesto/view3d/overlay/scene.hpp"

namespace hefesto::view3d::overlay {

/// The field datasets (reliability-visualization names; current density
/// is hefesto-3d-visualization's).
enum class FieldQuantity : std::uint8_t { current_density, ir_drop, ir_current, em_ratio, em_density, em_cut };

/// "current.density", "ir.drop", "ir.current", "em.ratio", "em.density",
/// "em.cut".
[[nodiscard]] std::string_view quantity_name(FieldQuantity quantity) noexcept;

/// The unit reliability-visualization gives the dataset: "mV", "mA", ""
/// (dimensionless), "mA/µm", "mA"; current density "mA/µm" (M9 may hand
/// another unit in FieldSet::unit, which is shown as given).
[[nodiscard]] std::string_view default_unit(FieldQuantity quantity) noexcept;

/// The overlay a quantity belongs to (current_density, ir_drop for both
/// IR datasets, electromigration for the three EM datasets).
[[nodiscard]] OverlayKind overlay_of(FieldQuantity quantity) noexcept;

/// One region-keyed value.
struct FieldSample {
  db::Rect area;                        // root coordinates
  std::optional<tech::TileType> type;   // the tile's type, nullopt for a non-tile region
  std::string key;                      // node, resistor or item name
  double value = 0.0;                   // in FieldSet::unit
};

struct FieldSet {
  FieldQuantity quantity = FieldQuantity::current_density;
  std::string run_id;
  std::string unit;       // empty: default_unit(quantity)
  std::string qualifier;  // "estimated", "approximate" or empty
  double warn_ratio = 0.8;  // em.ratio's r_warn (reliability-em-check default 0.8)
  std::vector<FieldSample> samples;
  /// The time point of a transient result in seconds (nullopt: an operating
  /// point or a dataset without time); shown in the legend notice.
  std::optional<double> time;
  /// Items of the source without a value (drawn as NaN samples in
  /// kNoDataColor) and without a position (not drawn), for the notice.
  std::size_t no_value = 0;
  std::size_t no_position = 0;
  /// The source cut its input at a cap (the excess was not read).
  bool truncated = false;
  /// Q-MISC-119 (approved 2026-11-30): empty, or parallel to `samples`
  /// (a resistor-edge source such as SimFieldSource): the seeds of each
  /// sample's net, tried in order. field_scene then draws the sample over
  /// the tiles of the first seed's net that lie in its area (each cut to
  /// the area, at its own type's heights) instead of over the whole area;
  /// a sample whose seeds give no tile there is drawn over its area as
  /// before and counted in a notice.
  std::vector<std::vector<NetSeed>> net_seeds;
};

/// What M9 implements to offer its results to the 3D view.
class FieldSource {
 public:
  FieldSource() = default;
  FieldSource(const FieldSource&) = default;
  FieldSource& operator=(const FieldSource&) = default;
  FieldSource(FieldSource&&) = default;
  FieldSource& operator=(FieldSource&&) = default;
  virtual ~FieldSource() = default;

  /// The quantities this source can give.
  [[nodiscard]] virtual std::vector<FieldQuantity> quantities() const = 0;
  /// The samples of one quantity, or why there are none.
  [[nodiscard]] virtual diag::Outcome<FieldSet> load(FieldQuantity quantity) const = 0;
  /// load(), reporting the warnings of what the source reads (e.g. the
  /// `.ext` / `.res.ext` readers' VIEW3D-OVERLAY-003/004) to `sink`, also
  /// when the load fails. The default reads nothing of its own and calls
  /// load(). Called off the UI thread; `sink` must be thread-safe.
  [[nodiscard]] virtual diag::Outcome<FieldSet> load_reporting(FieldQuantity quantity,
                                                               diag::DiagnosticSink& sink) const {
    (void)sink;
    return load(quantity);
  }
};

/// The dataset of `set` (keys and values as given, at most `max_values`
/// of them; run id, unit and qualifier carried; the finite range fitted).
[[nodiscard]] Dataset field_dataset(const FieldSet& set, std::size_t max_values = kMaxDatasetValues);

/// The scene of `set` (kind overlay_of(set.quantity)).
[[nodiscard]] OverlayScene field_scene(const MeshModel& mesh, const editor::EditorState& editor,
                                       const WindowState& window, const FieldSet& set,
                                       const GeometryOptions& options = {});

/// The em.ratio band color of `ratio` with threshold `warn_ratio`
/// (kNoDataColor for a non-finite ratio).
[[nodiscard]] Rgb ratio_color(double ratio, double warn_ratio) noexcept;

/// em.ratio's legend: the colors of ratio_color over the legend's range, a
/// hard step at each threshold (r_warn, 1.0) inside it, so the legend shows
/// the colors the items are drawn with and no ramp between bands. Public
/// since m10-reliability R4: the 2D heat map uses the same bands.
void set_band_stops(Legend& legend, double warn_ratio);

}  // namespace hefesto::view3d::overlay
