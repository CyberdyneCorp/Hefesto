// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `block` and `flow` commands and the hefesto-cli entry points
// (capability digital-flow-block-import "Block commands", capability
// digital-flow-run "Flow commands"; design D3, D4; Q-DIGITAL-11, approved
// 2026-12-03). Native commands with no magic-compat branch:
//   block import <source> [-macro <name>] [-view <file> <view id>]... [-name <n>]
//   block update <name> [-yes] | detach <name> <new name> | list | info <name>
//         | representation <name> abstract|full
//         | extraction <name> [abstract|transistor]      (Q-DIGITAL-97)
//   block place | halo | supply | check | pdn          (digital-flow-mixed-signal)
//   block symbol | export                              (digital-flow-mixed-signal, R3)
//   flow install add|remove|list|check | design new | config get|set
//        | macro add | run | resume | cancel | status | runs | keep | label
//        | delete | cleanup | results | report | compare | open
// The subcommand handlers live in one file per owner (src/core/src/digital/
// cmd/block_store_cmds.cpp, block_place_cmds.cpp, block_export_cmds.cpp,
// flow_cmds.cpp). Every subcommand is landed (the scaffold's
// not-implemented code is retired). `help block` and `help flow` list every
// subcommand.
//
// Owner: SCAFFOLD (skeleton); each workstream its subcommands.

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital {

/// Registers `block` and `flow`.
[[nodiscard]] bool register_commands(cmd::CommandRegistry& registry);

/// The subcommand names of `block` and `flow`, in help order.
[[nodiscard]] std::vector<std::string_view> block_subcommands();
[[nodiscard]] std::vector<std::string_view> flow_subcommands();

/// `hefesto-cli --block-import <source> [--name <n>]` (exit 0 on success,
/// 1 on failure; "Block commands").
struct CliBlockImportOptions {
  std::string source;
  std::optional<std::string> name;
  std::string project;  // "" = the current folder

  friend bool operator==(const CliBlockImportOptions&, const CliBlockImportOptions&) = default;
};
[[nodiscard]] int run_cli_block_import(const CliBlockImportOptions& options, editor::EditorState& editor,
                                       diag::DiagnosticSink& sink);

}  // namespace hefesto::digital
