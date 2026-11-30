// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PostScript writer (capability plot-output "PostScript file layout",
// "PostScript paint output", "PostScript cell outlines", "PostScript
// labels", "PostScript label margins"; openspec/changes/m10-plot-route/
// design.md D4, D8, "Area contracts" PS): a port of Magic's PlotPS with the
// embedded prologue assets/plot/magicps.pro.
//
// Owner: PS.

#pragma once

#include <ostream>
#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plot/cmd/commands.hpp"
#include "hefesto/plot/params/params.hpp"
#include "hefesto/plot/tech/plot_tech.hpp"

namespace hefesto::plot {

/// PLOT-PS-001 "Nothing to plot: the plotted area has zero width or
/// height." when `region.area` has no area (Q-MISC-48, both modes): the
/// `plot` command checks it before it creates the file.
[[nodiscard]] diag::Status check_postscript_area(const Region& region);

/// Writes the PostScript plot of `region` to `out` (Magic's PlotPS; the
/// prologue is the embedded assets/plot/magicps.pro). Refuses a zero-area
/// region before writing anything (check_postscript_area); a style naming
/// an undefined colour or pattern is reported to `context.sink`
/// (PLOT-PS-002) and skipped.
[[nodiscard]] diag::Status write_postscript(const Region& region, const PlotTech& plot_tech, const Params& params,
                                            const PlotContext& context, std::ostream& out);

/// `text` as a PostScript string body: `(`, `)` and `\` escaped (Q-MISC-42,
/// both modes). Used for labels, cell names and instance ids.
[[nodiscard]] std::string escape_ps_text(std::string_view text);

}  // namespace hefesto::plot
