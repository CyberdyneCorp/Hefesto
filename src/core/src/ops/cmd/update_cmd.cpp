// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs (openspec/changes/m13-operations tasks.md 2.4): `updates` is
// registered with its final name and answers OPS-NOTIMPL-001;
// `hefesto-cli --check-updates` reports the same code and exits 2.
//
// Owner: UPDATE (stubs by SCAFFOLD).

#include <utility>

#include "hefesto/cmd/command.hpp"
#include "hefesto/ops/cmd/cli.hpp"
#include "hefesto/ops/cmd/commands.hpp"
#include "hefesto/ops/not_implemented.hpp"

namespace hefesto::ops::cmd {

bool register_update_command(hefesto::cmd::CommandRegistry& registry) {
  hefesto::cmd::CommandSpec spec{
      "updates", "updates check [<manifest file>]|status|channel [stable|beta]",
      "Checks a signed update manifest without downloading anything, prints the update settings and the last "
      "accepted manifests, or reads and sets the update channel (capability hefesto-product-operations).",
      [](hefesto::cmd::CommandContext& /*context*/, const hefesto::cmd::Invocation& /*invocation*/) {
        return hefesto::cmd::CommandResult::failure(not_implemented("updates"));
      }};
  return !registry.add(std::move(spec), hefesto::cmd::kScriptClient).has_value();
}

int run_check_updates_cli(std::span<const std::string> /*args*/, const CliIo& io) {
  io.sink.emit(not_implemented("hefesto-cli --check-updates"));
  return kCliUsage;
}

}  // namespace hefesto::ops::cmd
