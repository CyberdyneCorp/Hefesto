// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The permission check at every host-function entry (capability
// plugin-security-and-platforms, Requirement "Permissions"; design D13).
// The abi trampolines call require_or_report() with the function's
// permission (abi::host_function_permission) before the implementation
// runs; run_command checks the command's class instead
// (perm/command_class.hpp) and calls it with the class's permission. Only
// the calling plugin's own grants count: nothing is inherited through
// dependencies.
//
// Owner: PERM.

#pragma once

#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin.h"
#include "hefesto/plugin/abi/plugin_slot.hpp"
#include "hefesto/plugin/perm/permission.hpp"

namespace hefesto::plugin::perm {

/// PLUGIN-SEC-001: "plugin <id>: <function> needs permission <permission>".
[[nodiscard]] hefesto::diag::Diagnostic permission_refused(const abi::PluginSlot& slot, std::string_view function,
                                                           std::string_view permission);

/// Done when `slot` holds `permission`; PLUGIN-SEC-001 naming the plugin,
/// `function` and the permission otherwise.
[[nodiscard]] hefesto::diag::Status require(const abi::PluginSlot& slot, const Permission& permission,
                                            std::string_view function);
[[nodiscard]] hefesto::diag::Status require(const abi::PluginSlot& slot, Kind kind, std::string_view function);

/// require() for a host function: HF_OK, or HF_E_PERMISSION after emitting
/// PLUGIN-SEC-001 through the slot's emitter.
[[nodiscard]] hf_status require_or_report(abi::PluginSlot& slot, const Permission& permission,
                                          std::string_view function);
[[nodiscard]] hf_status require_or_report(abi::PluginSlot& slot, Kind kind, std::string_view function);

}  // namespace hefesto::plugin::perm
