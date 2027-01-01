// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `shuttle` command and `hefesto-cli --shuttle` (capability
// tapeout-shuttle-packages "Shuttle export command"; design D10):
//   shuttle profiles ?-project <dir>?
//   shuttle export <profile> <folder> ?-top <cell>? ?-cell <design>?
//       ?-slot <name>? ?-zip <file>? ?-format gds|gds.gz|oas? ?-option <id>?
//       ?-netlist <file>? ?-abbrev <a>? ?-digits <nnnn>? ?-type <t>?
//       ?-set <key> <value>?... ?-project <dir>? ?-pdk <pin>? ?-draft?
//   shuttle validate <profile> <folder> ?-top <cell>? ?-option <id>? ?-project <dir>?
//   shuttle metadata <profile> <folder> get|set <key> ?<value>?
// Every subcommand returns a structured value (a Tcl dict: key value ...);
// `export` also prints the readiness summary (TAPEOUT-SHUTTLE-403 lines).
// An export that wrote its package succeeds with `exit` 0 (ready) or 1 (not
// ready); one that wrote nothing fails. `-project` defaults to the working
// directory. The export uses the ports of this build (default_ports()).
//
// `hefesto-cli --shuttle <profile> -o <folder> [--top] [--slot] [--zip]
// [--draft] [--project]` exits 0 (written and ready), 1 (written, not
// ready) or 2 (nothing written).
//
// cmd::register_all_commands calls register_shuttle_command.
//
// Owner: CMD.

#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/gds/write/subtree.hpp"
#include "hefesto/tapeout/shuttle/ports/shuttle_ports.hpp"

namespace hefesto::cmd {
class CommandContext;
}

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::shuttle {

/// Adds `shuttle` to `registry`; false on a duplicate (CMD-REGISTRY-001).
[[nodiscard]] bool register_shuttle_command(cmd::CommandRegistry& registry);

/// Ports the `shuttle` command uses; tests replace them (nullopt restores
/// default_ports()). Not thread-safe: set before commands run.
void set_command_ports(std::optional<ShuttlePorts> ports);

/// The options of `hefesto-cli --shuttle`.
struct CliShuttleOptions {
  std::string profile;                          // --shuttle <profile>
  std::filesystem::path folder;                 // -o <folder>
  std::optional<std::string> top;               // --top <cell>
  std::optional<std::string> slot;              // --slot <name>
  std::optional<std::filesystem::path> zip;     // --zip <file>
  bool draft = false;                           // --draft
  std::optional<std::filesystem::path> project;  // --project <dir>

  friend bool operator==(const CliShuttleOptions&, const CliShuttleOptions&) = default;
};

/// Loads a cell into the editor when it is not there yet (the CLI runs
/// `load <cell>`); false when it could not.
using CellLoader = std::function<bool(std::string_view cell)>;

/// Runs `shuttle export` for the CLI in `editor` (the project already
/// opened), prints the readiness summary and diagnostics to `sink`, and
/// returns the exit status (0, 1 or 2). `load` loads the top cell when the
/// editor does not hold it; `subtree` reads its unavailable subcells for the
/// layout writers. With `session`, the context of the CLI's session, the
/// seal-ring, fill and sign-off steps run in it as for `shuttle export`;
/// without one they are default_ports().
[[nodiscard]] int run_cli_shuttle(const CliShuttleOptions& options, editor::EditorState& editor,
                                  diag::DiagnosticSink& sink, const CellLoader& load = {},
                                  const gds::SubtreeLoader& subtree = {}, cmd::CommandContext* session = nullptr);

}  // namespace hefesto::tapeout::shuttle
