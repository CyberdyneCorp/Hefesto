// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What the CMD, IO, THREAD and FAULT host functions need of the session's
// plugin runtime,
// bound to each plugin slot (design D4: plugin::Runtime holds the command
// bridge and the io registry). The runtime binds its Services to every slot
// it creates, before the plugin's `init` runs, and unbinds them before the
// slot is destroyed; a host function of an unbound slot answers HF_E_STATE.
//
// Owner: CMD (openspec/changes/m13-plugins design D3).

#pragma once

#include <chrono>
#include <functional>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/plugin.h"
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

namespace hefesto::plugin::thread {
class Threads;
}

namespace hefesto::plugin::fault {
class Breadcrumb;
}

namespace hefesto::plugin::bridge {

/// A host function backed by another workstream's C++ code (design "As
/// landed (R2): THREAD and FAULT"): called after the trampoline's state check
/// and the bridge's permission and registration checks, with the calling
/// plugin's slot and its hf_value argument (borrowed for the call; copy what
/// is kept). An empty hook answers HF_E_UNSUPPORTED with CORE-NOTIMPL-014.
using ValueHook = std::function<hf_status(abi::PluginSlot& slot, const hf_value* value)>;

struct Services {
  Session* session = nullptr;                    // the command bridge (dispatcher, command thread)
  hefesto::cmd::CommandRegistry* commands = nullptr;  // where plugin commands are registered
  io::FormatRegistry* formats = nullptr;         // where importers and exporters are registered
  /// The project folder `file-write` targets must stay in (PERM, Q-PLUGIN-18).
  platform::Path project_root;
  /// Overrides the command-class check of `run_command`; empty: PERM's
  /// perm::admit() against `project_root`, read-class commands guarded.
  ClassCheck class_check;

  // ---- round 2: THREAD and FAULT (design D9, D15) ----
  /// post_command and submit_task (null: those functions answer HF_E_STATE).
  thread::Threads* threads = nullptr;
  /// The session's crash breadcrumb (null: no record is written).
  fault::Breadcrumb* breadcrumb = nullptr;
  /// Called once, on the thread of the callback, when a plugin's fault
  /// counter reaches 5 (PLUGIN-FAULT-001 already emitted); the runtime
  /// disables the plugin for the session between two commands.
  std::function<void(abi::PluginSlot& slot)> on_fault_limit;
  /// PLUGIN-PERF-001 threshold and the monotonic clock it is measured with
  /// (tests shorten or fake them); empty clock: std::chrono::steady_clock.
  std::chrono::nanoseconds long_callback = std::chrono::seconds{2};
  std::function<std::chrono::nanoseconds()> clock;

  // ---- round 2: hooks of the PANEL and OVERLAY workstreams ----
  /// register_panel (init-only; ui.panel; kind `panel` declared; at most 64
  /// per plugin, counted by the bridge on HF_OK), panel_set (ui.panel),
  /// overlay_publish (ui.overlay; kind `overlay` declared) and
  /// overlay_clear (ui.overlay).
  ValueHook register_panel;
  ValueHook panel_set;
  ValueHook overlay_publish;
  ValueHook overlay_clear;
};

/// Binds (or, with nullptr, unbinds) `services` to `slot`; not owned.
void bind(const abi::PluginSlot& slot, Services* services);
[[nodiscard]] Services* services_of(const abi::PluginSlot& slot);

/// PERM's command-class check for `slot` (perm::admit against the project
/// root; read-class commands run guarded), or Services::class_check when set.
[[nodiscard]] ClassCheck class_check_for(abi::PluginSlot& slot, const Services& services);

/// "Plugin input limits": panels per plugin.
inline constexpr std::uint32_t kMaxPanelsPerPlugin = 64;

}  // namespace hefesto::plugin::bridge
