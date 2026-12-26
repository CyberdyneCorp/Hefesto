// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private helpers of the explicit LVS console (console.cpp,
// console_log.cpp; M9 R11).
//
// Owner: LVSCMD.

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/lvs/cmd/console.hpp"

namespace hefesto::lvs::console_detail {

/// The console's `log` command (lvs-reports "Log and console routing").
[[nodiscard]] cmd::CommandResult log_command(ConsoleEnvironment& environment, const std::vector<std::string>& args);

/// M9 R13 (console_compare.cpp; row R13-LVS-2): the interactive comparison
/// commands `compare`, `iterate`, `run`, `verify` and `restart`, and
/// `equate nodes|elements`.
[[nodiscard]] std::vector<std::string> comparison_command_names();
[[nodiscard]] bool is_comparison_command(std::string_view name, const std::vector<std::string>& args);
[[nodiscard]] cmd::CommandResult comparison_command(ConsoleEnvironment& environment, std::string_view name,
                                                    const std::vector<std::string>& args);

/// Prints `text` on the console's stdout.
void print(ConsoleEnvironment& environment, std::string text);

}  // namespace hefesto::lvs::console_detail
