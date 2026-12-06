// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What the CMD and IO host functions need of the session's plugin runtime,
// bound to each plugin slot (design D4: plugin::Runtime holds the command
// bridge and the io registry). The runtime binds its Services to every slot
// it creates, before the plugin's `init` runs, and unbinds them before the
// slot is destroyed; a host function of an unbound slot answers HF_E_STATE.
//
// Owner: CMD (openspec/changes/m13-plugins design D3).

#pragma once

#include "hefesto/platform/file_system.hpp"
#include "hefesto/plugin/bridge/handler.hpp"
#include "hefesto/plugin/bridge/session.hpp"

namespace hefesto::cmd {
class CommandRegistry;
}

namespace hefesto::plugin::abi {
struct PluginSlot;
}

namespace hefesto::plugin::io {
class FormatRegistry;
}

namespace hefesto::plugin::bridge {

struct Services {
  Session* session = nullptr;                    // the command bridge (dispatcher, command thread)
  hefesto::cmd::CommandRegistry* commands = nullptr;  // where plugin commands are registered
  io::FormatRegistry* formats = nullptr;         // where importers and exporters are registered
  /// The project folder `file-write` targets must stay in (PERM, Q-PLUGIN-18).
  platform::Path project_root;
  /// Overrides the command-class check of `run_command`; empty: PERM's
  /// perm::admit() against `project_root`, read-class commands guarded.
  ClassCheck class_check;
};

/// Binds (or, with nullptr, unbinds) `services` to `slot`; not owned.
void bind(const abi::PluginSlot& slot, Services* services);
[[nodiscard]] Services* services_of(const abi::PluginSlot& slot);

}  // namespace hefesto::plugin::bridge
