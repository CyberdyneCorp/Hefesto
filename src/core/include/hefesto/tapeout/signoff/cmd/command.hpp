// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `signoff` command (capability tapeout-signoff-checklist "Sign-off
// command and headless mode"; openspec/changes/m13-tapeout-signoff/design.md
// D3 CMD, Q-TAPEOUT-67): run, status, list, report, waive, unwaive, attach,
// delete, profiles. Registered by the round-1 scaffold with every
// subcommand answering CORE-NOTIMPL-011 until CMD (round 2).
//
// Owner: CMD (scaffold stub: SCAFFOLD).

#pragma once

#include <array>
#include <string_view>

namespace hefesto::cmd {
class CommandRegistry;
}  // namespace hefesto::cmd

namespace hefesto::tapeout::signoff {

/// The subcommands of Q-TAPEOUT-67, in the spec's order.
inline constexpr std::array<std::string_view, 9> kSignoffSubcommands = {
    "run", "status", "list", "report", "waive", "unwaive", "attach", "delete", "profiles"};

/// Registers `signoff`; false when the name is already taken.
[[nodiscard]] bool register_signoff_command(cmd::CommandRegistry& registry);

}  // namespace hefesto::tapeout::signoff
