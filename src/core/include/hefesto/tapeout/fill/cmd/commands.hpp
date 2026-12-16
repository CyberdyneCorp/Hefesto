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
// cmd::register_all_commands calls register_commands. `fillgen run` and
// `fillgen clear` answer CORE-NOTIMPL-011 until the fill flows land
// (tasks.md 5, 7.1); every other subcommand is implemented (round 2).
// hefesto-cli --density and --fill run `density check` and `fillgen run`
// through the session's dispatcher (cli_density_words(), cli_fill_words())
// and map the result with cli_status().
//
// Owner: COMMANDS (registration: SCAFFOLD).

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/registry.hpp"

namespace hefesto::tapeout::fill {

/// The synopses `help fillgen` and `help density` print.
inline constexpr std::string_view kFillgenSynopsis =
    "fillgen run [-recipe <id>] [-gds_layers x99|x28] [-keep] [-o <dir>] | clear | status | recipe list [<pdk>] | "
    "recipe show <id> | nofill add|remove|list [<use>...]";
inline constexpr std::string_view kDensitySynopsis =
    "density check [<layout>...] [-rules <id>] [-o <dir>] | rules [<pdk>|<rule-set>] [-json <file>] | "
    "report [json|text]";

/// Registers `fillgen` and `density`; false if either name is taken.
[[nodiscard]] bool register_commands(cmd::CommandRegistry& registry);

/// Exit statuses of hefesto-cli --fill and --density.
inline constexpr int kCliPass = 0;
inline constexpr int kCliRuleFailure = 10;
inline constexpr int kCliError = 1;

struct CliFillOptions {
  std::filesystem::path layout;
  std::optional<std::string> recipe;
  bool keep = false;
  std::optional<std::string> gds_layers;  // x99 | x28 (Q-TAPEOUT-79)
  std::optional<std::filesystem::path> output_dir;
  friend bool operator==(const CliFillOptions&, const CliFillOptions&) = default;
};

struct CliDensityOptions {
  std::filesystem::path layout;
  std::optional<std::string> rules;
  std::optional<std::filesystem::path> output_dir;
  friend bool operator==(const CliDensityOptions&, const CliDensityOptions&) = default;
};

/// The command line --density runs: `density check <layout> [-rules <id>] [-o <dir>]`.
[[nodiscard]] std::vector<std::string> cli_density_words(const CliDensityOptions& options);
/// The command line --fill runs: `gds read <layout>` is done by the caller;
/// `fillgen run [-recipe <id>] [-gds_layers ..] [-keep] [-o <dir>]`.
[[nodiscard]] std::vector<std::string> cli_fill_words(const CliFillOptions& options);
/// The exit status of a headless run: 0 when every blocking rule passes,
/// 10 when a density rule fails or fill left a window below its minimum,
/// 1 for any other error.
[[nodiscard]] int cli_status(const cmd::CommandResult& result);

}  // namespace hefesto::tapeout::fill
