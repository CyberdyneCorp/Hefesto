// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to digital/cmd: the subcommand tables of `block` and `flow`, one
// function per owner file, merged by commands.cpp in help order. A handler
// receives the whole invocation (args[0] is the subcommand word).
//
// Owner: SCAFFOLD.

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/registry.hpp"

namespace hefesto::digital::detail {

struct Subcommand {
  std::string_view name;
  std::string_view synopsis;  // after the command and subcommand words
  cmd::Handler handler;
};

/// block_store_cmds.cpp (BLOCK/IMPORT): import, update, detach, list, info, representation.
[[nodiscard]] std::vector<Subcommand> block_store_subcommands();
/// block_place_cmds.cpp (PLACE): place, halo, supply, check, pdn.
[[nodiscard]] std::vector<Subcommand> block_place_subcommands();
/// block_export_cmds.cpp (MIXED, R3): symbol, export.
[[nodiscard]] std::vector<Subcommand> block_export_subcommands();
/// flow_cmds.cpp (CONFIG, RUN, RESULTS; R2/R3).
[[nodiscard]] std::vector<Subcommand> flow_subcommand_table();
/// flow_config_cmds.cpp (CONFIG, R2): the handler of `flow design`, `flow config` or `flow macro`.
[[nodiscard]] cmd::Handler flow_config_handler(std::string_view subcommand);
/// flow_run_cmds.cpp (RUN, R2): the handler of install, run, resume, cancel, status, runs, keep, label, delete, cleanup.
[[nodiscard]] cmd::Handler flow_run_handler(std::string_view name);
/// flow_results_cmds.cpp (RESULTS): the handler of `flow results|report|compare|open`.
[[nodiscard]] cmd::Handler flow_results_handler(std::string_view name);

/// A handler answering CORE-NOTIMPL-012 for `<command> <subcommand>`.
[[nodiscard]] cmd::Handler not_implemented_handler(std::string command, std::string subcommand);
/// A usage error (CMD-USAGE-001) raised as a Tcl error.
[[nodiscard]] cmd::CommandResult usage(std::string text);
/// A coded failure raised as a Tcl error.
[[nodiscard]] cmd::CommandResult fail(diag::Diagnostic error);

}  // namespace hefesto::digital::detail
