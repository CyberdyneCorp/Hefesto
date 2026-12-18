// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The one helper every plugin callback goes through (capability plugin-api,
// Requirements "Threading rules", "Fault handling", "Fault counter and
// breadcrumbs"; Q-PLUGIN-20, Q-PLUGIN-21; openspec/changes/m13-plugins
// design D9, D15): commands, importers, exporters, tasks, init and shutdown
// here, and the script, panel, overlay and check callbacks of later
// workstreams.
//
//   hf_status s = bridge::invoke(slot, fault::CallbackKind::command,
//                                [&] { return fn(slot.ctx(), user, &call, &result); });
//
// Around the call it
//   - opens a breadcrumb record (the runtime's fault::Breadcrumb, when the
//     slot's services have one) and closes it afterwards;
//   - on the command thread, times the call with the monotonic clock and
//     emits PLUGIN-PERF-001 (warning) through the slot's emitter when it ran
//     longer than Services::long_callback (2 s);
//   - feeds the status to the slot's fault counter; the call that makes it
//     reach 5 emits PLUGIN-FAULT-001 and asks the runtime, through
//     Services::on_fault_limit, to disable the plugin for the session (the
//     runtime does so between two commands, never inside the callback).
// Diagnostics emitted here land in the slot's open emitter callback, so a
// command's result carries them.
//
// Owner: CMD/FAULT (bridge/; openspec/changes/m13-plugins design D3).

#pragma once

#include <chrono>
#include <optional>
#include <utility>

#include "hefesto/plugin.h"
#include "hefesto/plugin/fault/breadcrumb.hpp"

namespace hefesto::plugin::abi {
struct PluginSlot;
}

namespace hefesto::plugin::bridge {

struct Services;

/// "Threading rules": a command-thread or UI-thread callback longer than
/// this produces PLUGIN-PERF-001.
inline constexpr std::chrono::nanoseconds kLongCallback = std::chrono::seconds{2};

class InvokeScope {
 public:
  InvokeScope(abi::PluginSlot& slot, fault::CallbackKind kind) noexcept;
  ~InvokeScope();
  InvokeScope(const InvokeScope&) = delete;
  InvokeScope& operator=(const InvokeScope&) = delete;
  InvokeScope(InvokeScope&&) = delete;
  InvokeScope& operator=(InvokeScope&&) = delete;

  /// Ends the call (see the file comment) and returns `status`.
  hf_status finish(hf_status status) noexcept;

 private:
  void close_breadcrumb() noexcept;

  abi::PluginSlot& slot_;
  fault::CallbackKind kind_;
  Services* services_ = nullptr;
  fault::Breadcrumb::Ticket ticket_ = fault::Breadcrumb::kNone;
  std::optional<std::chrono::nanoseconds> started_;
};

/// Runs `call` (returning hf_status) as one plugin callback of `kind`.
template <class Call>
hf_status invoke(abi::PluginSlot& slot, fault::CallbackKind kind, Call&& call) {
  InvokeScope scope{slot, kind};
  return scope.finish(std::forward<Call>(call)());
}

}  // namespace hefesto::plugin::bridge
