// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs (openspec/changes/m13-operations tasks.md 2.4):
// `crashreport` is registered with its final name and answers
// OPS-NOTIMPL-001; `hefesto-cli --crash-reports` reports the same code and
// exits 2.
//
// Owner: CRASH (stubs by SCAFFOLD).

#include <utility>

#include "hefesto/cmd/command.hpp"
#include "hefesto/ops/cmd/cli.hpp"
#include "hefesto/ops/cmd/commands.hpp"
#include "hefesto/ops/not_implemented.hpp"

namespace hefesto::ops::cmd {

bool register_crashreport_command(hefesto::cmd::CommandRegistry& registry) {
  hefesto::cmd::CommandSpec spec{
      "crashreport", "crashreport list|show <id>|send <id>|delete <id>|all",
      "Lists, shows, sends or deletes the pending crash reports (capability hefesto-product-operations).",
      [](hefesto::cmd::CommandContext& /*context*/, const hefesto::cmd::Invocation& /*invocation*/) {
        return hefesto::cmd::CommandResult::failure(not_implemented("crashreport"));
      }};
  return !registry.add(std::move(spec), hefesto::cmd::kScriptClient).has_value();
}

int run_crash_reports_cli(std::span<const std::string> /*args*/, const CliIo& io) {
  io.sink.emit(not_implemented("hefesto-cli --crash-reports"));
  return kCliUsage;
}

}  // namespace hefesto::ops::cmd
