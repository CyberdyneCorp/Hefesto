// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The operations flags of hefesto-cli (openspec/changes/m13-operations
// design D3 "CLI entry points"): src/cli/options.cpp parses them and
// src/cli/app.cpp hands each flag group to one function here, so the
// workstreams never edit the CLI files again:
//   --crash-reports list | show <id> | send <id> | delete <id>|all   run_crash_reports_cli
//   --telemetry show | delete | status                              run_telemetry_cli
//   --check-system                                                  run_check_system_cli
//   --check-updates [<manifest file>]                               run_check_updates_cli
//   --new-project <folder> --template <id> --pdk <name>             run_new_project_cli (cmd/project.hpp)
// The CLI never prompts (Q-TAPEOUT-131). Each returns the exit status: 0
// done, 1 refused or failed, 2 usage error or not implemented yet.
//
// Owner: SCAFFOLD (the declarations); each function's workstream (its body).

#pragma once

#include <functional>
#include <span>
#include <string>
#include <string_view>

#include "hefesto/diag/sink.hpp"

namespace hefesto::ops::cmd {

inline constexpr int kCliOk = 0;
inline constexpr int kCliFailure = 1;
inline constexpr int kCliUsage = 2;

/// Where a CLI entry point writes: results to `out` (one call per line,
/// without the newline), diagnostics to `sink`.
struct CliIo {
  std::function<void(std::string_view)> out;
  diag::DiagnosticSink& sink;
};

[[nodiscard]] int run_crash_reports_cli(std::span<const std::string> args, const CliIo& io);
[[nodiscard]] int run_telemetry_cli(std::span<const std::string> args, const CliIo& io);
[[nodiscard]] int run_check_system_cli(const CliIo& io);
[[nodiscard]] int run_check_updates_cli(std::span<const std::string> args, const CliIo& io);

}  // namespace hefesto::ops::cmd
