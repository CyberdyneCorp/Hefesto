// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `diff` command (capability hefesto-collaboration-and-diff "Structural
// layout diff", output; Q-COLLAB-7, -8; openspec/changes/m10-diff-collab
// design D6):
//
//   diff [-scope cell|hier|flat] [-metadata] [-json <file>] <a> [<b>]
//
// A side is a loaded cell (written to cell-file text in memory with
// magic-compat ON), a cell file path, `saved:<cell>` (the loaded cell's
// file on disk) or `git:<rev>:<path>` (the desktop's git service; without
// one COLLAB-GIT-004, and from a script, key macro, plugin or agent
// SCRIPT-SANDBOX-001, because it starts a process). With one side, `b` is the loaded cell of the same
// name. The text form is printed (COLLAB-DIFF-003), the JSON report written
// with `-json`, and the report returned as a nested Tcl list in the JSON
// order.
//
// cmd::register_all_commands calls register_diff_command.
//
// Owner: DIFF.

#pragma once

#include "hefesto/cmd/registry.hpp"
#include "hefesto/cmd/value.hpp"
#include "hefesto/collab/report/report.hpp"

namespace hefesto::collab {

/// Registers `diff` in the layout table.
[[nodiscard]] bool register_diff_command(cmd::CommandRegistry& registry);

/// The report tree as a Tcl value: objects as key/value lists, arrays as
/// lists, numbers as integers when they are integers, booleans as 1/0,
/// null as the empty string.
[[nodiscard]] cmd::Value to_value(const Node& node);

}  // namespace hefesto::collab
