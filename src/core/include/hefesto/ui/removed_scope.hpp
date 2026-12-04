// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The commands of the Magic capabilities removed from Hefesto's scope on
// 2026-12-03 (roadmap M12, Q-LEGACY-149..152): the channel router (`route`,
// `channels`, `*groute`, `*seeflags`), the gate-array router (`garoute`,
// `*garoute`), the netlist window and tool (`netlist` and the netlist
// client's commands, `specialopen netlist`, `send netlist`) and the IRSIM
// interface (`getnode`, the Tcl `irsim` helper). Magic's Tcl build
// registers them, so Hefesto keeps them registered (scripting-api
// "Command registration as script commands") and each one fails with
// UI-SCOPE-001 in both magic-compat modes.
//
// Owner: DISPATCH.

#pragma once

#include <span>
#include <string_view>

#include "hefesto/cmd/command.hpp"
#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::ui {

/// The layout-client commands of the removed capabilities, sorted.
[[nodiscard]] std::span<const std::string_view> removed_layout_commands() noexcept;

/// The netlist-client commands (netmenu/NMmain.c NMinit), in Magic's order.
[[nodiscard]] std::span<const std::string_view> removed_netlist_commands() noexcept;

/// UI-SCOPE-001: "<command>: not supported in Hefesto (removed from scope
/// 2026-12-03; see docs/roadmap.md M12)". `command` is the command as the
/// user names it (`route`, `specialopen netlist`, ...).
[[nodiscard]] diag::Diagnostic removed_from_scope(std::string_view command);

/// A failed command result carrying removed_from_scope(command).
[[nodiscard]] cmd::CommandResult removed_from_scope_result(std::string_view command);

}  // namespace hefesto::ui
