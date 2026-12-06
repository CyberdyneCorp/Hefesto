// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The deprecation mechanism (capability plugin-api, Requirement
// "Deprecation policy"; openspec/changes/m13-plugins design D5). A host
// function marked HF_DEPRECATED in hefesto/plugin.h calls
// note_deprecated_call() first: the first call per plugin, function and
// session emits one info PLUGIN-DEPR-001 naming the plugin, the function and
// its replacement; later calls emit nothing. API 1.0 deprecates nothing, so
// in round 1 only the unit tests call it (PLUGIN-VER-03 is round 2).
//
// Owner: ABI.

#pragma once

#include <cstddef>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::plugin::abi {

class DeprecationRecorder {
 public:
  /// Records a call of `function` (replacement `replacement`) by plugin
  /// `plugin_id`; returns the PLUGIN-DEPR-001 record the first time per
  /// (plugin, function), nullopt afterwards.
  [[nodiscard]] std::optional<hefesto::diag::Diagnostic> record(std::string_view plugin_id, std::string_view function,
                                                                std::string_view replacement);
  /// The number of distinct (plugin, function) pairs reported.
  [[nodiscard]] std::size_t reported() const;

 private:
  mutable std::mutex mutex_;
  std::set<std::pair<std::string, std::string>, std::less<>> seen_;
};

/// The session's recorder (one per process: a session is one process).
[[nodiscard]] DeprecationRecorder& session_deprecations() noexcept;

struct PluginSlot;

/// Records the call on the session recorder and, the first time, emits
/// PLUGIN-DEPR-001 through the slot's emitter.
void note_deprecated_call(PluginSlot& slot, std::string_view function, std::string_view replacement);

}  // namespace hefesto::plugin::abi
