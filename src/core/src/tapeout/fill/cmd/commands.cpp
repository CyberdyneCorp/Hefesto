// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `fillgen` and `density` commands (Q-TAPEOUT-44; design D12). Scaffold
// (tasks.md 2.2): both are registered and every known subcommand answers
// CORE-NOTIMPL-011; a missing or unknown subcommand is a usage error.
//
// Owner: COMMANDS (registration: SCAFFOLD).

#include "hefesto/tapeout/fill/cmd/commands.hpp"

#include <algorithm>
#include <array>
#include <span>
#include <string>
#include <utility>

#include "hefesto/cmd/context.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/tapeout/fill/not_implemented.hpp"

namespace hefesto::tapeout::fill {

namespace {

constexpr std::array<std::string_view, 5> kFillgenSubcommands = {"run", "clear", "status", "recipe", "nofill"};
constexpr std::array<std::string_view, 3> kDensitySubcommands = {"check", "rules", "report"};

cmd::CommandResult scaffold_dispatch(const cmd::Invocation& inv, std::string_view synopsis,
                                     std::span<const std::string_view> subcommands) {
  const bool known = !inv.args.empty() &&
                     std::find(subcommands.begin(), subcommands.end(), inv.args.front()) != subcommands.end();
  if (!known) {
    return cmd::CommandResult::failure(diag::make(diag::codes::kCmdUsage, "usage: " + std::string{synopsis}));
  }
  return cmd::CommandResult::failure(not_implemented(inv.name + " " + inv.args.front()));
}

}  // namespace

bool register_commands(cmd::CommandRegistry& registry) {
  cmd::CommandSpec fillgen{
      "fillgen", std::string{kFillgenSynopsis},
      "Generate, clear and inspect metal, poly and diffusion fill; list recipes; mark uses \"no fill over\" "
      "(capability tapeout-fill-and-density).",
      [](cmd::CommandContext& /*ctx*/, const cmd::Invocation& inv) {
        return scaffold_dispatch(inv, kFillgenSynopsis, kFillgenSubcommands);
      }};
  cmd::CommandSpec density{
      "density", std::string{kDensitySynopsis},
      "Run the PDK's density rules and write the reports; list rule sets; print the last report "
      "(capability tapeout-fill-and-density).",
      [](cmd::CommandContext& /*ctx*/, const cmd::Invocation& inv) {
        return scaffold_dispatch(inv, kDensitySynopsis, kDensitySubcommands);
      }};
  bool ok = !registry.add(std::move(fillgen)).has_value();
  ok = !registry.add(std::move(density)).has_value() && ok;
  return ok;
}

int run_cli_fill(const CliFillOptions& /*options*/) {
  return kCliError;  // COMMANDS (tasks.md 9.2)
}

int run_cli_density(const CliDensityOptions& /*options*/) {
  return kCliError;  // COMMANDS (tasks.md 9.2)
}

}  // namespace hefesto::tapeout::fill
