// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs (openspec/changes/m13-tapeout-shuttle tasks.md 2.4):
// `shuttle` is registered with its final name and every subcommand fails
// with CORE-NOTIMPL-011; `hefesto-cli --shuttle` reports the same code and
// exits 2 (nothing written).
//
// Owner: CMD.

#include "hefesto/tapeout/shuttle/cmd/commands.hpp"

#include <utility>

#include "hefesto/cmd/command.hpp"
#include "hefesto/tapeout/shuttle/not_implemented.hpp"
#include "hefesto/tapeout/shuttle/package/validate/readiness.hpp"

namespace hefesto::tapeout::shuttle {

bool register_shuttle_command(cmd::CommandRegistry& registry) {
  cmd::CommandSpec spec{
      "shuttle", "shuttle profiles|export|validate|metadata [args]",
      "Lists program profiles, exports a shuttle package (Tiny Tapeout, ChipFoundry, wafer.space, IHP), "
      "validates a package folder, or reads and sets one metadata field (capability tapeout-shuttle-packages).",
      [](cmd::CommandContext& /*context*/, const cmd::Invocation& /*invocation*/) {
        return cmd::CommandResult::failure(not_implemented("shuttle"));
      }};
  return !registry.add(std::move(spec)).has_value();
}

int run_cli_shuttle(const CliShuttleOptions& /*options*/, editor::EditorState& /*editor*/, diag::DiagnosticSink& sink) {
  sink.emit(not_implemented("hefesto-cli --shuttle"));
  return kExitNothingWritten;
}

}  // namespace hefesto::tapeout::shuttle
