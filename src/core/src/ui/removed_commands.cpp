// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The commands of the capabilities removed from scope on 2026-12-03
// (hefesto/ui/removed_scope.hpp; ui-command-dispatch "Commands of removed
// capabilities"). Each is registered in the table Magic's Tcl build puts it
// in and fails with UI-SCOPE-001 in both magic-compat modes. Owner: DISPATCH.
// (Magic ref: dbwind/DBWcommands.c:398, 613-617, 671-699;
// netmenu/NMmain.c:480-548)

#include <array>
#include <string>
#include <utility>

#include "hefesto/ui/diag_codes.hpp"
#include "hefesto/ui/removed_scope.hpp"
#include "ui/command_util.hpp"

namespace hefesto::ui {

namespace {

// DBWcommands.c: getnode (NO_SIM_MODULE unset), the ROUTE_MODULE commands
// other than `iroute`/`*iroute`/`*mzroute`, and the netlist tool's
// `netlist`.
constexpr std::array<std::string_view, 8> kLayoutCommands = {
    "*garoute", "*groute", "*seeflags", "channels", "garoute", "getnode", "netlist", "route"};

// NMinit's command table.
constexpr std::array<std::string_view, 19> kNetlistCommands = {
    "add",   "cleanup",  "cull",    "dnet",  "dterm",      "extract", "find",      "flush",   "joinnets", "netlist",
    "print", "pushbutton", "ripup", "savenetlist", "shownet", "showterms", "trace", "verify",  "writeall"};

constexpr std::string_view kNetlistClient = "netlist";

cmd::Handler removed_handler(std::string_view name) {
  return [command = std::string{name}](cmd::CommandContext& /*ctx*/, const cmd::Invocation& /*inv*/) {
    return removed_from_scope_result(command);
  };
}

cmd::CommandSpec removed_spec(std::string_view name) {
  return {std::string{name}, std::string{name},
          "Not supported in Hefesto: removed from scope 2026-12-03 (docs/roadmap.md M12); fails with UI-SCOPE-001.",
          removed_handler(name)};
}

}  // namespace

std::span<const std::string_view> removed_layout_commands() noexcept {
  return kLayoutCommands;
}

std::span<const std::string_view> removed_netlist_commands() noexcept {
  return kNetlistCommands;
}

diag::Diagnostic removed_from_scope(std::string_view command) {
  return diag::make(codes::kRemovedFromScope,
                    std::string{command} + ": not supported in Hefesto (removed from scope 2026-12-03; see docs/roadmap.md M12)");
}

cmd::CommandResult removed_from_scope_result(std::string_view command) {
  return cmd::CommandResult::failure(removed_from_scope(command));
}

namespace detail {

bool register_removed_commands(cmd::CommandRegistry& registry) {
  bool ok = true;
  for (const std::string_view name : kLayoutCommands) {
    ok = !registry.add(removed_spec(name), cmd::kLayoutClient).has_value() && ok;
  }
  for (const std::string_view name : kNetlistCommands) {
    ok = !registry.add(removed_spec(name), kNetlistClient).has_value() && ok;
  }
  return ok;
}

}  // namespace detail

}  // namespace hefesto::ui
