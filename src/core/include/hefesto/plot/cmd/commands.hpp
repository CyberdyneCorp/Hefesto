// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `plot` command and the plotted region (capability plot-output "Plot
// command and plotted region"; openspec/changes/m10-plot-route/design.md
// D4, D7, "Area contracts" PLOTCMD). The option set is Q-MISC-51 (a):
// postscript, pnm, svg, parameters, help.
//
// cmd::register_all_commands calls register_plot_command.
//
// Owner: PLOTCMD (the `svg` case: EXPORT, by agreement, design D4).

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::db {
class CellDef;
struct CellUse;
}

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::plot {

/// The output format of a `plot` invocation.
enum class Format : std::uint8_t { postscript, pnm, svg };

/// What a `plot` invocation asked for, after argument parsing.
struct PlotRequest {
  Format format = Format::postscript;
  std::string file;          // as typed; the extension rule is plot/io's
  std::string layers;        // the layer list as typed; empty = the window's visible layers
  int pnm_width = 1000;      // `plot pnm` pixel width (Magic's default)
};

/// The plotted region: the root cell, the area in root coordinates and
/// what is drawn (design D7).
struct Region {
  const db::CellDef* root = nullptr;  // not owned
  db::Rect area;
  tech::TypeMask layers;   // the paint types plotted
  bool labels = false;     // labels shown and dbw_labelSize >= 0
  bool subcells = true;    // subcell outlines (always, as Magic)
  /// The plotted window's expansion state (Magic's xMask): whether the
  /// hierarchy is plotted inside `use` (paint and labels) or as its
  /// outline. Empty = every use expanded (Magic's xMask 0).
  std::function<bool(const db::CellUse&)> expanded;
};

/// What a writer needs besides the region, the technology and the
/// parameters (design D4, D16).
struct PlotContext {
  bool magic_compat = true;
  const std::atomic<bool>* cancel = nullptr;  // the interrupt token; nullptr = not cancellable
  /// Magic's TxPrintf lines of a writer (progress, dimensions): the `plot`
  /// command prints them on standard output. Empty = dropped.
  std::function<void(const std::string&)> progress;
  /// Where a writer reports its warnings and errors besides the one it
  /// returns (e.g. PLOT-PS-002); nullptr = dropped. Not owned.
  diag::DiagnosticSink* sink = nullptr;
  /// max(RtrMetalWidth, RtrPolyWidth) of the technology's `router` section
  /// (Magic's default 2): the PostScript label offset is a eighth of it.
  int router_width = 2;
};

/// The window, area and layer mask of `request` ("Plot command and plotted
/// region"): PLOT-CMD-002 without a layout window, the layer-list parser's
/// error for a bad `request.layers`.
[[nodiscard]] diag::Outcome<Region> resolve_region(const editor::EditorState& editor, const PlotRequest& request);

/// Adds `plot` to `registry`; false on a duplicate (CMD-REGISTRY-001).
[[nodiscard]] bool register_plot_command(cmd::CommandRegistry& registry);

}  // namespace hefesto::plot
