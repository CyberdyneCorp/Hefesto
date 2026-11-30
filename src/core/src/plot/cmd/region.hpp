// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plotted window lookup shared by the `plot` command and
// resolve_region (private to plot/cmd).
//
// Owner: PLOTCMD.

#pragma once

#include <string_view>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/plot/cmd/commands.hpp"
#include "hefesto/view/window.hpp"

namespace hefesto::plot::detail {

inline constexpr std::string_view kNoWindowCode = "PLOT-CMD-002";

/// The layout window under the pointer, else the only layout window
/// (Magic's ToolGetPoint, then windCheckOnlyWindow); nullptr when neither
/// exists or the window shows no cell.
[[nodiscard]] const view::LayoutWindow* plot_window(const editor::EditorState& editor);

/// "The cursor must be over a layout window to plot." (PLOT-CMD-002).
[[nodiscard]] diag::Diagnostic no_window();

}  // namespace hefesto::plot::detail
