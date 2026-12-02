// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `shuttle` command and `hefesto-cli --shuttle` (capability
// tapeout-shuttle-packages "Shuttle export command"; design D10):
//   shuttle profiles
//   shuttle export <profile> <folder> ?-top <cell>? ?-slot <name>? ?-zip <file>? ?-draft?
//   shuttle validate <profile> <folder>
//   shuttle metadata <profile> <folder> get|set <key> ?<value>?
// `hefesto-cli --shuttle <profile> -o <folder> [--top] [--slot] [--zip]
// [--draft] [--project]` exits 0 (written and ready), 1 (written, not
// ready) or 2 (nothing written).
//
// cmd::register_all_commands calls register_shuttle_command.
//
// Owner: CMD (scaffold stubs by SCAFFOLD answer CORE-NOTIMPL-011).

#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::shuttle {

/// Adds `shuttle` to `registry`; false on a duplicate (CMD-REGISTRY-001).
[[nodiscard]] bool register_shuttle_command(cmd::CommandRegistry& registry);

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

/// Runs `shuttle export` for the CLI in `editor` (the project already
/// opened), reports its diagnostics to `sink`, and returns the exit status
/// (0, 1 or 2).
[[nodiscard]] int run_cli_shuttle(const CliShuttleOptions& options, editor::EditorState& editor,
                                  diag::DiagnosticSink& sink);

}  // namespace hefesto::tapeout::shuttle
