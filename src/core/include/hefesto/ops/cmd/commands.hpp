// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The operations commands (capability hefesto-product-operations;
// openspec/changes/m13-operations design D6, D8, D9):
//   crashreport list | show <id> | send <id> | delete <id>|all   (CRASH)
//   telemetry show | delete | status                            (TELEMETRY, round 2)
//   updates check [<manifest file>] | status | channel [stable|beta] (UPDATE)
//   preferences set <key> <value> | firstlaunch done | preview <category> (CONSENT)
// The update command is `updates`: in Magic `update` abbreviates
// `updatedisplay`, which keeps that meaning in both magic-compat modes.
// `project` is in cmd/project.hpp. cmd::register_all_commands calls each
// register function once.
//
// Owner: SCAFFOLD (the declarations); each command's workstream (its body).

#pragma once

#include "hefesto/cmd/registry.hpp"

namespace hefesto::ops::cmd {

/// Each adds its command to `registry`; false on a duplicate (CMD-REGISTRY-001).
[[nodiscard]] bool register_crashreport_command(hefesto::cmd::CommandRegistry& registry);
[[nodiscard]] bool register_telemetry_command(hefesto::cmd::CommandRegistry& registry);
[[nodiscard]] bool register_update_command(hefesto::cmd::CommandRegistry& registry);
/// `preferences set|firstlaunch done|preview` (CONSENT; the desktop's consent screens).
[[nodiscard]] bool register_preferences_command(hefesto::cmd::CommandRegistry& registry);

/// True for the origins of the user's own action (a desktop control or the
/// console: gui; a line typed at hefesto-cli: cli). Consent changes
/// (`preferences set`, `preferences firstlaunch done`, `updates channel
/// <name>`) run only from these; scripts, plugins and agents get
/// OPS-CONSENT-006.
[[nodiscard]] bool user_origin(hefesto::cmd::Origin origin) noexcept;

}  // namespace hefesto::ops::cmd
