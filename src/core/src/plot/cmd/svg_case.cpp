// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `plot svg` (capability plot-output "SVG plot"; design D4, D10): a stub
// until EXPORT replaces this file's body with the scene export (the case is
// EXPORT's by agreement with PLOTCMD). The `plot` command has checked the
// window and the argument count before it calls run_plot_svg.
//
// Owner: EXPORT (stub by PLOTCMD).

#include "plot/cmd/svg_case.hpp"

#include "hefesto/plot/not_implemented.hpp"

namespace hefesto::plot::detail {

cmd::CommandResult run_plot_svg(cmd::CommandContext& /*context*/, const PlotRequest& /*request*/) {
  return cmd::CommandResult::failure(not_implemented("plot svg"));
}

}  // namespace hefesto::plot::detail
