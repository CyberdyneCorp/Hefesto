// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The checks every registration host function makes before it reads its
// descriptor (capability plugin-api, requirements "Plugin lifecycle",
// "Plugin input limits"): only while `init` runs (PLUGIN-REG-003,
// HF_E_STATE), only declared extension kinds (PLUGIN-REG-001,
// HF_E_UNDECLARED), and at most `cap` registrations of the kind
// (PLUGIN-REG-004, HF_E_LIMIT). Shared by bridge/ (commands) and io/
// (importers, exporters). Owner: CMD (openspec/changes/m13-plugins
// design D3).

#pragma once

#include <cstdint>
#include <string_view>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/plugin.h"
#include "hefesto/plugin/abi/plugin_slot.hpp"

namespace hefesto::plugin::bridge {

/// "Plugin input limits": registrations per plugin.
inline constexpr std::uint32_t kMaxCommandsPerPlugin = 1024;
/// "Plugin input limits": schema arguments and enum values.
inline constexpr std::uint32_t kMaxSchemaArgs = 32;
inline constexpr std::uint32_t kMaxEnumValues = 256;
inline constexpr std::size_t kMaxEnumValueBytes = 64;

/// HF_OK when `slot` may register one more extension of `kind`; otherwise
/// the status, after the refusal was emitted through the slot's emitter.
[[nodiscard]] hf_status begin_registration(abi::PluginSlot& slot, abi::ExtensionKind kind, std::uint32_t cap,
                                           std::string_view function);

/// Emits `failure` for the slot and answers its status (HF_E_LIMIT for
/// PLUGIN-REG-004, HF_E_INVALID_ARG otherwise).
[[nodiscard]] hf_status refuse(abi::PluginSlot& slot, hefesto::diag::Diagnostic failure);

}  // namespace hefesto::plugin::bridge
