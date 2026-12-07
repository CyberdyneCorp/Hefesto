// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: ABI (openspec/changes/m13-plugins design D5).

#include "hefesto/plugin/abi/plugin_slot.hpp"

#include <array>
#include <utility>

namespace hefesto::plugin::abi {

namespace {

constexpr std::array<std::string_view, 8> kStateNames{"discovered", "verified", "loaded",   "initialized",
                                                      "active",     "failed",   "disabled", "unloaded"};
constexpr std::array<std::string_view, kExtensionKindCount> kKindIds{"command", "panel",   "importer",   "exporter",
                                                                     "check",   "overlay", "pdk-adapter"};

}  // namespace

std::string_view state_name(SlotState state) noexcept {
  return kStateNames[static_cast<std::size_t>(state)];
}

bool may_call_host(SlotState state) noexcept {
  return state == SlotState::loaded || state == SlotState::initialized || state == SlotState::active;
}

std::string_view extension_kind_id(ExtensionKind kind) noexcept {
  return kKindIds[static_cast<std::size_t>(kind)];
}

std::optional<ExtensionKind> parse_extension_kind(std::string_view id) noexcept {
  for (std::size_t i = 0; i < kKindIds.size(); ++i) {
    if (kKindIds[i] == id) {
      return static_cast<ExtensionKind>(i);
    }
  }
  return std::nullopt;
}

void HostAllocations::adopt(void* handle, Deleter deleter) {
  const std::lock_guard lock{mutex_};
  live_[handle] = std::move(deleter);
}

hf_status HostAllocations::release(void* handle) {
  if (handle == nullptr) {
    return HF_OK;
  }
  Deleter deleter;
  {
    const std::lock_guard lock{mutex_};
    const auto it = live_.find(handle);
    if (it == live_.end()) {
      return HF_E_INVALID_ARG;
    }
    deleter = std::move(it->second);
    live_.erase(it);
  }
  if (deleter) {
    deleter();
  }
  return HF_OK;
}

void HostAllocations::release_all() {
  std::map<void*, Deleter> all;
  {
    const std::lock_guard lock{mutex_};
    all.swap(live_);
  }
  for (auto& [handle, deleter] : all) {
    if (deleter) {
      deleter();
    }
  }
}

std::size_t HostAllocations::live() const {
  const std::lock_guard lock{mutex_};
  return live_.size();
}

void release_plugin_buffer(PluginSlot& slot, void* ptr) noexcept {
  if (ptr == nullptr || slot.plugin_api.release == nullptr) {
    return;
  }
  (void)slot.plugin_api.release(slot.plugin_api.user, ptr);
}

}  // namespace hefesto::plugin::abi
