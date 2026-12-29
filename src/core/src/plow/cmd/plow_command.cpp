// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `plow` command (capability plow, "plow command"; openspec/changes/
// m12-plowing design D10). Round 1 (scaffold, tasks.md 3.2) ports the
// command surface that needs no engine: the option table and Magic's
// Lookup(), the direction fallback, the missing/ambiguous/invalid option
// errors and `plow help`. Every other option and every direction answers
// CORE-NOTIMPL-015 until the CMD workstream lands it (tasks.md 9.1).
//
// Ported from Magic VLSI 8.3.694 plow/PlowCmd.c:84-330 (CmdPlow),
// Copyright (C) 1985, 1990 Regents of the University of California (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: CMD (openspec/changes/m12-plowing design D3).

#include "hefesto/plow/cmd/commands.hpp"

#include <array>
#include <string>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/keywords.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/plow/not_implemented.hpp"

namespace hefesto::plow {

namespace {

constexpr std::string_view kReportCode = "PLOW-CMD-001";
constexpr std::string_view kErrorCode = "PLOW-CMD-002";

// cmdPlowOption, in Magic's order (PLOWBOUND .. PLOWNOSTRAIGHTEN).
constexpr std::array<std::string_view, 9> kOptions = {
    "boundary\tset boundary around area plowing may affect",
    "help\t\tprint this help information",
    "horizon n\tset the horizon for jog introduction to n lambda",
    "jogs\t\treenable jog insertion (set horizon to 0)",
    "selection [direction [amount]]\n\t\tplow the selection",
    "straighten\tautomatically straighten jogs after each plow",
    "noboundary\tremove boundary around area plowing may affect",
    "nojogs\t\tdisable jog insertion (infinite jog horizon)",
    "nostraighten\tdon't automatically straighten jogs after each plow",
};

constexpr std::size_t kHelp = 1;

void report(cmd::CommandContext& ctx, std::string text) {
  ctx.emit(diag::make(kReportCode, std::move(text)));
}

void error(cmd::CommandContext& ctx, std::string text) {
  ctx.emit(diag::make(kErrorCode, std::move(text)));
}

// usage2: TxError("  Type \"plow help\" for help.\n").
cmd::CommandResult usage(cmd::CommandContext& ctx) {
  error(ctx, "  Type \"plow help\" for help.");
  return cmd::CommandResult::success();
}

cmd::CommandResult help(cmd::CommandContext& ctx) {
  std::string text = "Plow commands have the form \"plow option\",\nwhere option is one of:\n\n";
  for (const std::string_view option : kOptions) {
    text += "  " + std::string{option} + "\n";
  }
  text += "\nOption may also be any Manhattan direction, which\ncauses the plow to be moved in that direction.";
  report(ctx, std::move(text));
  return cmd::CommandResult::success();
}

std::string option_name(std::string_view entry) {
  return std::string{entry.substr(0, entry.find_first_of(" \t\n"))};
}

cmd::CommandResult plow_command(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  if (inv.args.empty()) {
    return usage(ctx);
  }
  const std::string& word = inv.args.front();
  const cmd::LookupResult option = cmd::lookup(word, kOptions);
  if (option.match == cmd::Match::ambiguous) {
    error(ctx, "Ambiguous plowing option: \"" + word + "\"");
    return usage(ctx);
  }
  if (option.match == cmd::Match::found) {
    if (option.index == kHelp) {
      return help(ctx);
    }
    return cmd::CommandResult::failure(not_implemented("plow " + option_name(kOptions[option.index])));
  }
  // GeoNameToPos(argv[1], TRUE, FALSE): a Manhattan direction, silently.
  if (!cmd::parse_direction(word, true).ok()) {
    error(ctx, "\"" + word + "\" isn't a valid plow option.  Type \"plow help\" for help.");
    return cmd::CommandResult::success();
  }
  return cmd::CommandResult::failure(not_implemented("plow " + word));
}

}  // namespace

std::span<const std::string_view> plow_options() noexcept {
  return kOptions;
}

bool register_plow_command(cmd::CommandRegistry& registry) {
  return !registry
              .add(cmd::CommandSpec{"plow", "plow option [args]",
                                    "Stretching and compaction: plows the box or the selection; type \"plow help\".",
                                    plow_command},
                   cmd::kLayoutClient)
              .has_value();
}

}  // namespace hefesto::plow
