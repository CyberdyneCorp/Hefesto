// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli --macro-export <cell> <dir>` (capability
// digital-flow-mixed-signal "Export for top-level digital flows"; tasks.md
// 12.7; design D4 "CMD"). Loads `<cell>` from the current folder's cell
// search path when it is not loaded yet, then plans and writes the macro
// package `<dir>/<cell>/` (lef -hide, no SPICE). Exit 0 when the package
// was written, 1 when it was refused (diagnostics on `sink`).
//
// Owner: MIXED (handler in src/core/src/digital/cmd/block_export_cmds.cpp).

#pragma once

#include <string>

#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::cmd {
class Dispatcher;
}
namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital::macro {

struct CliMacroExportOptions {
  std::string cell;
  std::string dir;

  friend bool operator==(const CliMacroExportOptions&, const CliMacroExportOptions&) = default;
};

}  // namespace hefesto::digital::macro

namespace hefesto::digital {

/// `dispatcher` runs `load <cell>` (when the cell is not loaded) and the
/// `block export` command, so the CLI and the command share one path; their
/// diagnostics go through the dispatcher's sink.
[[nodiscard]] int run_cli_macro_export(const macro::CliMacroExportOptions& options, editor::EditorState& editor,
                                       cmd::Dispatcher& dispatcher);

}  // namespace hefesto::digital
