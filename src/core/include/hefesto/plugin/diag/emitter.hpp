// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostics from plugins (capability plugin-api, Requirements
// "Diagnostics from plugins" and "Plugin input limits"; Q-PLUGIN-17,
// Q-PLUGIN-16; openspec/changes/m13-plugins design D12).
//
// One Emitter per plugin. Every record gets the origin
// `plugin:<id>@<version>`. A code that does not match `<PREFIX>-<WORD>-<nnn>`
// (PREFIX the manifest prefix upper-cased, WORD [A-Z][A-Z0-9]{0,15}, three
// digits) becomes PLUGIN-DIAG-001 with the severity kept and the original
// code in the text. A severity other than info, warning or error is
// recorded as error. At most 10 000 records per callback are kept; the rest
// are dropped and one PLUGIN-DIAG-002 with the count closes the callback.
// The limits are the same with magic-compat ON and OFF.
//
// The core's diag::Diagnostic has no origin field yet, so the origin travels
// beside it in PluginDiagnostic (open item for hefesto-diagnostics) and is
// written at the head of the text when a record leaves the plugin area
// (with_origin).
//
// Thread safety: emit() and emit_host() may be called from any thread.
//
// Owner: ABI.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/plugin.h"
#include "hefesto/plugin/namespaces.hpp"

namespace hefesto::plugin::diag {

inline constexpr std::size_t kMaxDiagnosticsPerCallback = 10'000;

struct PluginDiagnostic {
  Diagnostic diagnostic;
  std::string origin;  // "plugin:<id>@<version>"

  friend bool operator==(const PluginDiagnostic&, const PluginDiagnostic&) = default;
};

using Sink = std::function<void(const PluginDiagnostic&)>;

/// The record as a core diagnostic that still names its plugin: the text
/// starts with `plugin:<id>@<version>: ` (Requirement "Diagnostics from
/// plugins"). Every place a PluginDiagnostic leaves the plugin area goes
/// through this until diag::Diagnostic has an origin field.
[[nodiscard]] Diagnostic with_origin(PluginDiagnostic record);

/// Whether `code` matches `<PREFIX>-<WORD>-<nnn>` for `prefix` (the manifest
/// prefix, compared upper-cased).
[[nodiscard]] bool valid_plugin_code(std::string_view code, std::string_view prefix) noexcept;

/// The severity a plugin's HF_SEVERITY_* value is recorded with.
[[nodiscard]] Severity map_severity(std::int32_t severity) noexcept;

/// The record for a plugin diagnostic whose strings have been checked:
/// the code validated or rewritten to PLUGIN-DIAG-001, the severity mapped.
[[nodiscard]] Diagnostic normalize(std::int32_t severity, std::string_view code, std::string_view text,
                                   std::string_view prefix);

class Emitter {
 public:
  Emitter() = default;
  Emitter(const Emitter&) = delete;
  Emitter& operator=(const Emitter&) = delete;

  /// Names the plugin: origin `plugin:<id>@<version>`, codes checked
  /// against `prefix`.
  void bind(std::string_view id, std::string_view version, std::string_view prefix);
  /// Where records go as they are emitted (the session's diagnostic sink).
  void set_sink(Sink sink);
  [[nodiscard]] std::string origin() const;

  /// A record from the plugin (host->emit_diagnostic): reads `raw` within
  /// its struct_size, checks its strings (UTF-8, no NUL, 4 KiB code, 64 KiB
  /// text) and records it. HF_E_INVALID_ARG for a null or malformed record
  /// (nothing recorded); HF_OK otherwise, also when the record was dropped
  /// by the per-callback cap.
  hf_status emit(const hf_diagnostic* raw);
  /// A record the host makes about this plugin (PLUGIN-SEC-001, ...): gets
  /// the origin and is never capped.
  void emit_host(Diagnostic diagnostic);

  /// Starts a callback: the per-callback count restarts. Nested callbacks of
  /// the same plugin (run_command reaching another of its commands) share
  /// the outermost callback's count.
  void begin_callback();
  /// Ends a callback: emits PLUGIN-DIAG-002 when records were dropped and
  /// returns the callback's records (including that one) for the command
  /// result. Empty for an inner callback.
  std::vector<PluginDiagnostic> end_callback();

  /// Records kept in the current callback / dropped by its cap.
  [[nodiscard]] std::size_t kept() const;
  [[nodiscard]] std::size_t dropped() const;

 private:
  void record_locked(Diagnostic diagnostic);

  mutable std::mutex mutex_;
  std::string id_;
  std::string version_;
  std::string prefix_;
  Sink sink_;
  int depth_ = 0;
  std::size_t kept_ = 0;
  std::size_t dropped_ = 0;
  std::vector<PluginDiagnostic> current_;
};

/// RAII begin_callback / end_callback (the records are discarded; use the
/// Emitter directly when they are needed).
class CallbackScope {
 public:
  explicit CallbackScope(Emitter& emitter) : emitter_(emitter) { emitter_.begin_callback(); }
  ~CallbackScope() { (void)emitter_.end_callback(); }
  CallbackScope(const CallbackScope&) = delete;
  CallbackScope& operator=(const CallbackScope&) = delete;

 private:
  Emitter& emitter_;
};

}  // namespace hefesto::plugin::diag
