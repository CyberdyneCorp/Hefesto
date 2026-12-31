// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PNG export of the heat map with its legend (capability
// reliability-visualization, "Touch and platform parity"; openspec/changes/
// m10-reliability design D12) through the view export of hefesto-rendering
// (display/export/export.hpp).
//
// Owner: VIS.

#pragma once

#include <ostream>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/display/export/export.hpp"
#include "hefesto/display/scene.hpp"
#include "hefesto/reliability/vis/heat_map.hpp"

namespace hefesto::reliability {

/// Draws a heat-map scene (rectangles, hatches, markers) and its legend, in
/// the lower-left corner, on an export canvas.
void draw_heat_map(display::ExportCanvas& canvas, const HeatMapScene& scene);

/// Writes `layout` with the heat map of `dataset` above it, and the legend.
/// `options.view` gives the view (the window's mapping, for the view's
/// resolution or a chosen size); without it the layout's bounds are fitted
/// into the pixel size. `um_per_unit` is the cell's scale. Errors as
/// display::export_png.
[[nodiscard]] diag::Status export_heat_map_png(const display::LayoutScene& layout, const VisDataset& dataset,
                                               double um_per_unit, const HeatMapOptions& heat,
                                               const display::ExportOptions& options, std::ostream& out);

}  // namespace hefesto::reliability
