// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: ABI (openspec/changes/m13-plugins design D5).

#include "hefesto/plugin/abi/deprecation.hpp"

#include <string>
#include <utility>

#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/abi/plugin_slot.hpp"

namespace hefesto::plugin::abi {

std::optional<hefesto::diag::Diagnostic> DeprecationRecorder::record(std::string_view plugin_id,
                                                                     std::string_view function,
                                                                     std::string_view replacement) {
  {
    const std::lock_guard lock{mutex_};
    if (!seen_.emplace(std::string{plugin_id}, std::string{function}).second) {
      return std::nullopt;
    }
  }
  auto d = hefesto::diag::make(codes::kDeprecated, "plugin " + std::string{plugin_id} + " called deprecated " +
                                                       std::string{function} + "; use " + std::string{replacement});
  d.severity = hefesto::diag::Severity::info;
  return d;
}

std::size_t DeprecationRecorder::reported() const {
  const std::lock_guard lock{mutex_};
  return seen_.size();
}

DeprecationRecorder& session_deprecations() noexcept {
  static DeprecationRecorder recorder;
  return recorder;
}

void note_deprecated_call(PluginSlot& slot, std::string_view function, std::string_view replacement) {
  if (auto d = session_deprecations().record(slot.id, function, replacement)) {
    slot.emitter.emit_host(std::move(*d));
  }
}

}  // namespace hefesto::plugin::abi
