// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The 2D heat map's scene (capability reliability-visualization, "2D heat
// map"; openspec/changes/m10-reliability design D12): a dataset turned into
// filled pixel rectangles, markers and a legend for one view, with the
// colour maps and the em.ratio bands of the 3D overlays. A pure function of
// the dataset: it holds no layout data and writes nothing, so the overlay
// cannot change or be saved with a cell. The canvas draws the scene above
// the layout layers and below the selection; vis/export.hpp composites it
// into a PNG.
//
// Owner: VIS.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/reliability/vis/vis.hpp"
#include "hefesto/view/window.hpp"
#include "hefesto/view3d/overlay/legend.hpp"

namespace hefesto::reliability {

/// The part of the layout a view shows: pixel (0, 0) is the lower-left
/// corner of the drawing area at (x0_um, y0_um); y grows upwards.
struct HeatView {
  double x0_um = 0.0;
  double y0_um = 0.0;
  double px_per_um = 1.0;
  int width = 0;
  int height = 0;
};

/// The view of a layout window (its mapping and the cell's scale).
[[nodiscard]] HeatView heat_view(const view::ViewMapping& mapping, double um_per_unit);

struct HeatMapOptions {
  int opacity_percent = 70;  // 0..100, clamped
  /// The user's range in the dataset's unit; nullopt: [0, max]. A range
  /// that is not finite or not increasing is ignored. Not used by em.ratio.
  std::optional<double> range_min;
  std::optional<double> range_max;
  bool log_scale = false;  // not used by em.ratio
  /// The IR drop budget (mV) shown as a threshold; from drop_budget_mv().
  std::optional<double> budget_mv;
};

/// A filled rectangle in pixels, clipped to the view.
struct HeatRect {
  double x0 = 0.0;
  double y0 = 0.0;
  double x1 = 0.0;
  double y1 = 0.0;
  view3d::overlay::Rgb rgb{};
  double alpha = 1.0;    // 0..1, the opacity and the intensity in the band
  bool hatched = false;  // no value (an unchecked item)
  std::size_t region = 0;  // into VisDataset::regions
};

/// The side of a marker's screen bin, in pixels.
inline constexpr int kMarkerBin = 8;

/// The marker of the worst item smaller than a pixel in one screen bin.
struct HeatMarker {
  int bin_x = 0;  // the bin covers pixels [8 bin_x, 8 bin_x + 8)
  int bin_y = 0;
  view3d::overlay::Rgb rgb{};
  double alpha = 1.0;
  std::size_t region = 0;
};

struct Threshold {
  double value = 0.0;
  std::string label;  // `budget`, `r_warn`, `limit`
};

struct HeatLegend {
  view3d::overlay::Legend scale;  // title, unit, range, stops, ticks
  std::vector<Threshold> thresholds;
  bool log_scale = false;
  std::string run_id;
  std::string qualifier;
  std::string notice;  // stale, truncated, unavailable; one sentence each
};

struct HeatMapScene {
  std::vector<HeatRect> rects;      // in drawing order: the highest value last
  std::vector<HeatMarker> markers;  // by (bin_y, bin_x)
  HeatLegend legend;
};

/// Items are drawn where at least one side covers a pixel (a thinner side is
/// drawn one pixel wide); the others give their bin's marker.
[[nodiscard]] HeatMapScene heat_map_scene(const VisDataset& dataset, const HeatView& view,
                                          const HeatMapOptions& options = {});

/// The smallest budget of the run's supplies in mV (run.json); nullopt for
/// an EM run.
[[nodiscard]] std::optional<double> drop_budget_mv(const StoredRun& run);

}  // namespace hefesto::reliability
