// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PNM writer (capability plot-output "PNM rasterisation and file
// format", "Platform mechanism of plot output", "Plot output safety and
// limits"; openspec/changes/m10-plot-route/design.md D4, D9, D18, "Area
// contracts" PNM): a port of Magic's PlotPNM writing a binary `P6` image,
// rows top first.
//
// Messages: Magic's TxPrintf lines (forced downsampling, "PNM image
// dimensions", "Empty region, no plot", the interrupt) and TxError lines go
// to PnmScene::sink as PLOT-PNM-* diagnostics (info severity for the
// TxPrintf lines); the "<n>% done" lines go to PlotContext::progress. The
// caller (plot/cmd, through plot/io's AtomicFile) commits the file only
// when PnmInfo::written is set.
//
// Owner: PNM.

#pragma once

#include <ostream>

#include "hefesto/connect/tree.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/plot/cmd/commands.hpp"
#include "hefesto/plot/params/params.hpp"
#include "hefesto/plot/tech/plot_tech.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::plot {

/// What write_pnm produced.
struct PnmInfo {
  int width = 0;       // image size in pixels
  int height = 0;
  int downsample = 0;  // the downsampling applied (the parameter, or the forced value)
  /// The image was written to the stream (false: "Empty region, no plot",
  /// or interrupted; the caller discards the file).
  bool written = false;
  bool interrupted = false;  // " *** interrupted ***" was reported
};

/// What write_pnm needs besides the region, the plot styles and the
/// parameters (the `Region` carries no technology and no window).
struct PnmScene {
  /// The technology the layout uses: home planes (contacts are painted once,
  /// Magic's DBTreeSrUniqueTiles) and, with no `plot` section, the display
  /// styles of the default colours. Required (PLOT-PNM-010 when null).
  const tech::Technology* technology = nullptr;
  /// The plotted window's expansion state (Magic's xMask); empty: every use
  /// is expanded.
  connect::Descend descend;
  /// Where the display styles of the defaults are found when the technology
  /// has no `plot` section (as the technology loader passes them to
  /// read_plot_section).
  StyleSource styles;
  /// Magic's TxPrintf and TxError lines; nullptr: dropped.
  diag::DiagnosticSink* sink = nullptr;
};

/// Writes the PNM plot of `region`, `width` pixels wide, to `out`.
/// Errors (nothing usable written): PLOT-PNM-002 (does not fit even with
/// 2^15 downsampling), PLOT-PNM-003 (more than 65 535 pixels on a side),
/// PLOT-PNM-004 (width <= 0), PLOT-PNM-005 (the `plot` section failed to
/// load), PLOT-PNM-010 (no technology in `scene`).
[[nodiscard]] diag::Outcome<PnmInfo> write_pnm(const Region& region, const PlotTech& plot_tech, const Params& params,
                                               const PlotContext& context, int width, std::ostream& out,
                                               const PnmScene& scene = {});

}  // namespace hefesto::plot
