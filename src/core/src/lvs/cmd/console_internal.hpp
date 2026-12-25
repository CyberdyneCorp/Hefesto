// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private helpers of the explicit LVS console (console.cpp,
// console_log.cpp; M9 R11).
//
// Owner: LVSCMD.

#pragma once

#include <string>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/lvs/cmd/console.hpp"

namespace hefesto::lvs::console_detail {

/// The console's `log` command (lvs-reports "Log and console routing").
[[nodiscard]] cmd::CommandResult log_command(ConsoleEnvironment& environment, const std::vector<std::string>& args);

/// Prints `text` on the console's stdout.
void print(ConsoleEnvironment& environment, std::string text);

}  // namespace hefesto::lvs::console_detail
