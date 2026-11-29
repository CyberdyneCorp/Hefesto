// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
#pragma once
#include "hefesto/cmd/command.hpp"
#include "hefesto/plot/cmd/commands.hpp"
namespace hefesto::plot::detail { [[nodiscard]] cmd::CommandResult run_plot_svg(cmd::CommandContext& context, const PlotRequest& request); }
