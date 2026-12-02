// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold of the `signoff` command (openspec/changes/m13-tapeout-signoff
// tasks.md 2.1, Q-TAPEOUT-67): registered with every subcommand answering
// CORE-NOTIMPL-011; no subcommand or an unknown one answers the usage
// error. CMD (tasks 14.1, 14.2) replaces this file.
//
// Owner: CMD (scaffold stub: SCAFFOLD).

#include "hefesto/tapeout/signoff/cmd/command.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/tapeout/signoff/not_implemented.hpp"

namespace hefesto::tapeout::signoff {

namespace {

constexpr std::string_view kUsage =
    "signoff run|status|list|report|waive|unwaive|attach|delete|profiles [args]";

cmd::CommandResult run_signoff_command(cmd::CommandContext& /*ctx*/, const cmd::Invocation& inv) {
  const bool known = !inv.args.empty() && std::find(kSignoffSubcommands.begin(), kSignoffSubcommands.end(),
                                                    std::string_view{inv.args.front()}) != kSignoffSubcommands.end();
  if (!known) {
    return cmd::CommandResult::failure(diag::make(diag::codes::kCmdUsage, "usage: " + std::string{kUsage}));
  }
  return cmd::CommandResult::failure(signoff::not_implemented("signoff " + inv.args.front()));
}

}  // namespace

bool register_signoff_command(cmd::CommandRegistry& registry) {
  cmd::CommandSpec spec{
      "signoff", std::string{kUsage},
      "Runs the tapeout sign-off checklist on a GDS or OASIS file and manages its runs, waivers and attached "
      "reports (capability tapeout-signoff-checklist).",
      run_signoff_command};
  return !registry.add(std::move(spec)).has_value();
}

}  // namespace hefesto::tapeout::signoff
