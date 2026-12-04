// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `block` and `flow` commands (Q-DIGITAL-11; cmd/commands.hpp):
// registration and dispatch over the per-owner subcommand tables. Native
// commands: no magic-compat branch, every error is a coded diagnostic raised
// as a Tcl error.
//
// Owner: SCAFFOLD.

#include "hefesto/digital/cmd/commands.hpp"

#include <string>
#include <utility>

#include "digital/cmd/subcommands.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/digital/not_implemented.hpp"

namespace hefesto::digital {

namespace detail {

cmd::Handler not_implemented_handler(std::string command, std::string subcommand) {
  return [command = std::move(command), subcommand = std::move(subcommand)](cmd::CommandContext&,
                                                                            const cmd::Invocation&) {
    return cmd::CommandResult::raised(not_implemented(command + " " + subcommand));
  };
}

cmd::CommandResult usage(std::string text) {
  return cmd::CommandResult::raised(diag::make(diag::codes::kCmdUsage, std::move(text)));
}

cmd::CommandResult fail(diag::Diagnostic error) {
  return cmd::CommandResult::raised(std::move(error));
}

}  // namespace detail

namespace {

std::vector<detail::Subcommand> block_table() {
  std::vector<detail::Subcommand> table = detail::block_store_subcommands();
  for (auto* part : {&detail::block_place_subcommands, &detail::block_export_subcommands}) {
    for (detail::Subcommand& sub : (*part)()) {
      table.push_back(std::move(sub));
    }
  }
  return table;
}

std::string synopsis_of(std::string_view command, const std::vector<detail::Subcommand>& table) {
  std::string out{command};
  for (std::size_t i = 0; i < table.size(); ++i) {
    out += i == 0 ? " " : " | ";
    out += table[i].name;
    if (!table[i].synopsis.empty()) {
      out += ' ';
      out += table[i].synopsis;
    }
  }
  return out;
}

cmd::Handler dispatcher(std::string command, std::vector<detail::Subcommand> table) {
  return [command = std::move(command), table = std::move(table)](cmd::CommandContext& ctx,
                                                                  const cmd::Invocation& inv) {
    if (!inv.args.empty()) {
      for (const detail::Subcommand& sub : table) {
        if (sub.name == inv.args[0]) {
          return sub.handler(ctx, inv);
        }
      }
    }
    return detail::usage("Usage: " + synopsis_of(command, table));
  };
}

std::vector<std::string_view> names_of(const std::vector<detail::Subcommand>& table) {
  std::vector<std::string_view> out;
  out.reserve(table.size());
  for (const detail::Subcommand& sub : table) {
    out.push_back(sub.name);
  }
  return out;
}

}  // namespace

std::vector<std::string_view> block_subcommands() {
  return names_of(block_table());
}

std::vector<std::string_view> flow_subcommands() {
  return names_of(detail::flow_subcommand_table());
}

bool register_commands(cmd::CommandRegistry& registry) {
  auto block = block_table();
  auto flow = detail::flow_subcommand_table();
  cmd::CommandSpec block_spec{
      "block", synopsis_of("block", block),
      "Imports hardened digital blocks (LibreLane macros) into the project, switches their abstract and full "
      "representations, updates and detaches them, and places them with halo and supply hookup "
      "(capabilities digital-flow-block-import, digital-flow-mixed-signal).",
      dispatcher("block", std::move(block))};
  cmd::CommandSpec flow_spec{
      "flow", synopsis_of("flow", flow),
      "Configures and runs the user's LibreLane installation on a design folder and browses the run results "
      "(capabilities digital-flow-run, digital-flow-results).",
      dispatcher("flow", std::move(flow))};
  const bool block_ok = !registry.add(std::move(block_spec)).has_value();
  const bool flow_ok = !registry.add(std::move(flow_spec)).has_value();
  return block_ok && flow_ok;
}

}  // namespace hefesto::digital
