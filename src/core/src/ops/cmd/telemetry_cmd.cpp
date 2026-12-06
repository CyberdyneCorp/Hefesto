// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs (openspec/changes/m13-operations tasks.md 2.4): `telemetry`
// is registered with its final name and answers OPS-NOTIMPL-001;
// `hefesto-cli --telemetry` reports the same code and exits 2.
//
// Owner: TELEMETRY (stubs by SCAFFOLD).

#include <utility>

#include "hefesto/cmd/command.hpp"
#include "hefesto/ops/cmd/cli.hpp"
#include "hefesto/ops/cmd/commands.hpp"
#include "hefesto/ops/not_implemented.hpp"

namespace hefesto::ops::cmd {

bool register_telemetry_command(hefesto::cmd::CommandRegistry& registry) {
  hefesto::cmd::CommandSpec spec{
      "telemetry", "telemetry show|delete|status",
      "Shows the queued usage-telemetry records exactly as they would be sent, deletes them, or prints the "
      "telemetry setting and queue size (capability hefesto-product-operations).",
      [](hefesto::cmd::CommandContext& /*context*/, const hefesto::cmd::Invocation& /*invocation*/) {
        return hefesto::cmd::CommandResult::failure(not_implemented("telemetry"));
      }};
  return !registry.add(std::move(spec), hefesto::cmd::kScriptClient).has_value();
}

int run_telemetry_cli(std::span<const std::string> /*args*/, const CliIo& io) {
  io.sink.emit(not_implemented("hefesto-cli --telemetry"));
  return kCliUsage;
}

}  // namespace hefesto::ops::cmd
