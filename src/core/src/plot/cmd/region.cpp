// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plotted window and region (capability plot-output "Plot command and
// plotted region"; design D7): the layout window under the pointer, else
// the only layout window; the box when it lies in that window's root cell,
// else the root's bounding box; the window's visible layers, labels when the
// window shows them, and subcell outlines, unless a layer list replaces
// them. Hefesto keeps no per-window label size (Magic's dbw_labelSize), so
// "labels shown" is the window's label visibility: what a headless Magic
// run (label size 0) plots.
// (Magic ref: plot/plotCmd.c:165-192, commands/CmdSubrs.c CmdParseLayers)
//
// Owner: PLOTCMD.

#include "plot/cmd/region.hpp"

#include <utility>

#include "db/edit_util.hpp"
#include "hefesto/db/labels.hpp"
#include "hefesto/db/layer_list.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace hefesto::plot {

namespace detail {

const view::LayoutWindow* plot_window(const editor::EditorState& editor) {
  const view::LayoutWindow* window = nullptr;
  if (editor.command_point) {
    window = editor.windows.find(editor.command_point->window);
  }
  if (window == nullptr && editor.windows.size() == 1) {
    window = editor.windows.current();  // windCheckOnlyWindow
  }
  return window != nullptr && window->root() != nullptr ? window : nullptr;
}

diag::Diagnostic no_window() {
  return diag::make(kNoWindowCode, "The cursor must be over a layout window to plot.");
}

}  // namespace detail

diag::Outcome<Region> resolve_region(const editor::EditorState& editor, const PlotRequest& request) {
  const view::LayoutWindow* window = detail::plot_window(editor);
  if (window == nullptr) {
    return detail::no_window();
  }
  Region region;
  region.root = window->root();
  const db::CellDef* box_root = db::edit::box_root(editor);
  region.area = editor.box && box_root == region.root ? *editor.box : region.root->bbox();
  region.layers = window->visible_types();
  region.labels = window->labels_visible();
  region.subcells = true;
  region.expanded = [window](const db::CellUse& use) { return window->is_expanded(use); };
  if (request.layers.empty()) {
    return region;
  }
  diag::Outcome<db::LayerList> list = db::parse_layer_list(request.layers, *editor.technology);
  if (!list.ok()) {
    return list.error();
  }
  region.layers = list.value().types;
  region.layers.clear_type(db::kLabelsPseudoType);
  region.layers.clear_type(db::kSubcellPseudoType);
  region.labels = list.value().labels;
  region.subcells = list.value().subcells;
  return region;
}

}  // namespace hefesto::plot
