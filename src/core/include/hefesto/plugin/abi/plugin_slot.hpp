// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// One loaded (or loadable) plugin as the host sees it
// (openspec/changes/m13-plugins design D4, D5, D8). The registry (LOADER)
// owns the slots, one per plugin, never moved (hf_ctx points into it);
// every other module reaches the calling plugin through slot_of(ctx).
//
// Field ownership: id, version, prefix, api_*, declared, state, runtime
// (LOADER, from the manifest and the lifecycle); granted (PERM, from the
// grants); plugin_api, host_api, functions, allocations (ABI);
// emitter (ABI); registrations, in_init (ABI checks, LOADER resets);
// faults (FAULT, through bridge::invoke);
// compat (the session's settings, set by LOADER).
//
// Owner: ABI.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/plugin.h"
#include "hefesto/plugin/abi/host_table.hpp"
#include "hefesto/plugin/diag/emitter.hpp"
#include "hefesto/plugin/fault/counter.hpp"
#include "hefesto/plugin/perm/permission.hpp"

namespace hefesto::plugin::abi {
struct PluginSlot;
}  // namespace hefesto::plugin::abi

/// The C ABI's hf_ctx: the plugin a host-function call comes from.
struct hf_ctx_s {
  hefesto::plugin::abi::PluginSlot* slot = nullptr;
};

namespace hefesto::plugin::registry {
class Runtime;
}  // namespace hefesto::plugin::registry

namespace hefesto::plugin::abi {

/// The lifecycle states of plugin-api "Plugin lifecycle".
enum class SlotState : std::uint8_t { discovered, verified, loaded, initialized, active, failed, disabled, unloaded };

[[nodiscard]] std::string_view state_name(SlotState state) noexcept;

/// Whether a plugin in `state` may call host functions (loaded through
/// active: init runs in `loaded`/`initialized`).
[[nodiscard]] bool may_call_host(SlotState state) noexcept;

/// The extension points of plugin-api "Extension points", in table order.
enum class ExtensionKind : std::uint8_t { command, panel, importer, exporter, check, overlay, pdk_adapter };
inline constexpr std::size_t kExtensionKindCount = 7;

/// The manifest id of `kind` ("pdk-adapter").
[[nodiscard]] std::string_view extension_kind_id(ExtensionKind kind) noexcept;
[[nodiscard]] std::optional<ExtensionKind> parse_extension_kind(std::string_view id) noexcept;

/// Buffers and handles the host gave this plugin, released through
/// host->release (rule 5: freed by the side that allocated them).
class HostAllocations {
 public:
  using Deleter = std::function<void()>;

  /// Registers `handle`, freed by `deleter` when the plugin releases it.
  void adopt(void* handle, Deleter deleter);
  /// Frees `handle`: HF_OK; HF_E_INVALID_ARG for a pointer this plugin was
  /// not given (or already released). A null handle is HF_OK.
  hf_status release(void* handle);
  /// Frees everything still held (the plugin is unloaded or disabled).
  void release_all();
  [[nodiscard]] std::size_t live() const;

 private:
  mutable std::mutex mutex_;
  std::map<void*, Deleter> live_;
};

/// Registrations made so far, per kind (Q-PLUGIN-16 caps).
struct RegistrationCounts {
  std::array<std::uint32_t, kExtensionKindCount> by_kind{};

  [[nodiscard]] std::uint32_t& operator[](ExtensionKind kind) noexcept {
    return by_kind[static_cast<std::size_t>(kind)];
  }
  [[nodiscard]] std::uint32_t operator[](ExtensionKind kind) const noexcept {
    return by_kind[static_cast<std::size_t>(kind)];
  }
};

struct PluginSlot {
  PluginSlot() { ctx_.slot = this; }
  PluginSlot(const PluginSlot&) = delete;
  PluginSlot& operator=(const PluginSlot&) = delete;
  PluginSlot(PluginSlot&&) = delete;
  PluginSlot& operator=(PluginSlot&&) = delete;
  ~PluginSlot() { allocations.release_all(); }

  // Identity (manifest).
  std::string id;       // "org.example.viafix"
  std::string version;  // "1.2.0"
  std::string prefix;   // "viafix"
  std::uint32_t api_major = HF_API_VERSION_MAJOR;  // manifest api.major
  std::uint32_t api_minor_min = 0;                 // manifest api.minorMin
  std::array<bool, kExtensionKindCount> declared{};  // manifest provides

  SlotState state = SlotState::discovered;
  perm::PermissionSet granted;
  compat::CompatSettings compat;

  // ABI.
  hf_plugin_api plugin_api{};  // read within its struct_size (zero beyond)
  hf_host_api host_api{};      // this plugin's table (make_host_table)
  HostFunctionTable functions;
  HostAllocations allocations;
  diag::Emitter emitter;
  bool in_init = false;  // registrations are accepted only while init runs
  // Every callback must run on the command thread (a script plugin's
  // interpreter belongs to the thread that created it): its exporters are
  // not moved to a worker (Q-PLUGIN-51).
  bool command_thread_only = false;
  RegistrationCounts registrations;

  // FAULT: consecutive faulting callbacks (Q-PLUGIN-20; bridge::invoke
  // records every callback, init resets it).
  fault::Counter faults;

  registry::Runtime* runtime = nullptr;  // the session's plugin runtime (LOADER)

  [[nodiscard]] bool declares(ExtensionKind kind) const noexcept { return declared[static_cast<std::size_t>(kind)]; }
  void declare(ExtensionKind kind) noexcept { declared[static_cast<std::size_t>(kind)] = true; }
  /// The hf_ctx handed to this plugin.
  [[nodiscard]] hf_ctx ctx() noexcept { return &ctx_; }
  /// `plugin:<id>@<version>`.
  [[nodiscard]] std::string origin() const { return "plugin:" + id + "@" + version; }

 private:
  hf_ctx_s ctx_;
};

/// The slot behind `ctx`, nullptr for a null ctx.
[[nodiscard]] inline PluginSlot* slot_of(hf_ctx ctx) noexcept {
  return ctx == nullptr ? nullptr : ctx->slot;
}

/// Frees a buffer the plugin returned (an hf_value owner_token) through the
/// plugin's release callback; a null pointer or a plugin without release is
/// a no-op. Errors from the plugin are ignored (nothing can be done).
void release_plugin_buffer(PluginSlot& slot, void* ptr) noexcept;

}  // namespace hefesto::plugin::abi
