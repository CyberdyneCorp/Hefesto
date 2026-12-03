// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `fillgen` and `density` commands and the headless --fill/--density
// runs (capability tapeout-fill-and-density "Fill and density commands";
// Q-TAPEOUT-44; design D12 and "Area contracts" COMMANDS). The name `fill`
// stays Magic's paint command.
//
//   fillgen run|clear|status|recipe|nofill ...
//   density check|rules|report ...
//
// cmd::register_all_commands calls register_commands. Until COMMANDS lands,
// every subcommand answers CORE-NOTIMPL-011 and run_cli_* return kCliError.
//
// Owner: COMMANDS (registration: SCAFFOLD).

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/cmd/registry.hpp"

namespace hefesto::tapeout::fill {

/// The synopses `help fillgen` and `help density` print.
inline constexpr std::string_view kFillgenSynopsis = "fillgen run|clear|status|recipe|nofill [args]";
inline constexpr std::string_view kDensitySynopsis = "density check|rules|report [args]";

/// Registers `fillgen` and `density`; false if either name is taken.
[[nodiscard]] bool register_commands(cmd::CommandRegistry& registry);

/// Exit statuses of hefesto-cli --fill and --density (Q-TAPEOUT-44).
inline constexpr int kCliPass = 0;
inline constexpr int kCliRuleFailure = 10;
inline constexpr int kCliError = 1;

struct CliFillOptions {
  std::filesystem::path layout;
  std::optional<std::string> recipe;
  bool keep = false;
  std::optional<std::filesystem::path> output_dir;
};

struct CliDensityOptions {
  std::filesystem::path layout;
  std::optional<std::string> rules;
  std::optional<std::filesystem::path> output_dir;
};

[[nodiscard]] int run_cli_fill(const CliFillOptions& options);
[[nodiscard]] int run_cli_density(const CliDensityOptions& options);

}  // namespace hefesto::tapeout::fill
