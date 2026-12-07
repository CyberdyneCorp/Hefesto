// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: ABI (openspec/changes/m13-plugins design D12, Q-PLUGIN-17).

#include "hefesto/plugin/diag/emitter.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <utility>

#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/abi/strings.hpp"
#include "hefesto/plugin/abi/struct_reader.hpp"

namespace hefesto::plugin::diag {

namespace {

constexpr std::size_t kMaxWordBytes = 16;

bool upper_or_digit(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

bool digit(char c) {
  return c >= '0' && c <= '9';
}

std::string upper(std::string_view text) {
  std::string out{text};
  std::transform(out.begin(), out.end(), out.begin(),
                 [](char c) { return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); });
  return out;
}

/// WORD: [A-Z][A-Z0-9]{0,15}.
bool valid_word(std::string_view word) {
  if (word.empty() || word.size() > kMaxWordBytes || word.front() < 'A' || word.front() > 'Z') {
    return false;
  }
  return std::all_of(word.begin(), word.end(), upper_or_digit);
}

bool valid_number(std::string_view number) {
  return number.size() == 3 && std::all_of(number.begin(), number.end(), digit);
}

}  // namespace

bool valid_plugin_code(std::string_view code, std::string_view prefix) noexcept {
  if (prefix.empty()) {
    return false;
  }
  const std::string head = upper(prefix) + "-";
  if (!code.starts_with(head)) {
    return false;
  }
  const auto rest = code.substr(head.size());
  const auto dash = rest.rfind('-');
  if (dash == std::string_view::npos) {
    return false;
  }
  return valid_word(rest.substr(0, dash)) && valid_number(rest.substr(dash + 1));
}

Severity map_severity(std::int32_t severity) noexcept {
  switch (severity) {
    case HF_SEVERITY_INFO:
      return Severity::info;
    case HF_SEVERITY_WARNING:
      return Severity::warning;
    default:
      return Severity::error;
  }
}

Diagnostic normalize(std::int32_t severity, std::string_view code, std::string_view text, std::string_view prefix) {
  Diagnostic out;
  out.severity = map_severity(severity);
  if (valid_plugin_code(code, prefix)) {
    out.code = std::string{code};
    out.text = std::string{text};
  } else {
    out.code = std::string{codes::kDiagRewritten};
    out.text = "[" + std::string{code} + "] " + std::string{text};
  }
  return out;
}

Diagnostic with_origin(PluginDiagnostic record) {
  Diagnostic out = std::move(record.diagnostic);
  if (!record.origin.empty()) {
    out.text = record.origin + ": " + out.text;
  }
  return out;
}

void Emitter::bind(std::string_view id, std::string_view version, std::string_view prefix) {
  const std::lock_guard lock{mutex_};
  id_ = std::string{id};
  version_ = std::string{version};
  prefix_ = std::string{prefix};
}

void Emitter::set_sink(Sink sink) {
  const std::lock_guard lock{mutex_};
  sink_ = std::move(sink);
}

std::string Emitter::origin() const {
  const std::lock_guard lock{mutex_};
  return "plugin:" + id_ + "@" + version_;
}

hf_status Emitter::emit(const hf_diagnostic* raw) {
  const auto record = abi::read_struct<hf_diagnostic>(raw);
  if (!record) {
    return HF_E_INVALID_ARG;
  }
  const auto code = abi::check_str(record->code, abi::kMaxDescriptorString, "diagnostic code");
  const auto text = abi::check_str(record->text, abi::kMaxHelpText, "diagnostic text");
  const auto cell = abi::check_str(record->cell, abi::kMaxDescriptorString, "diagnostic cell");
  if (!code || !text || !cell) {
    return HF_E_INVALID_ARG;
  }
  const std::lock_guard lock{mutex_};
  if (kept_ >= kMaxDiagnosticsPerCallback) {
    ++dropped_;
    return HF_OK;
  }
  Diagnostic diagnostic = normalize(record->severity, code.value(), text.value(), prefix_);
  if (record->has_location != 0) {
    diagnostic.location = LayoutLocation{std::string{cell.value()}, record->x, record->y};
  }
  ++kept_;
  record_locked(std::move(diagnostic));
  return HF_OK;
}

void Emitter::emit_host(Diagnostic diagnostic) {
  const std::lock_guard lock{mutex_};
  record_locked(std::move(diagnostic));
}

void Emitter::record_locked(Diagnostic diagnostic) {
  PluginDiagnostic record{std::move(diagnostic), "plugin:" + id_ + "@" + version_};
  if (sink_) {
    sink_(record);
  }
  if (depth_ > 0) {
    current_.push_back(std::move(record));
  }
}

void Emitter::begin_callback() {
  const std::lock_guard lock{mutex_};
  if (depth_++ == 0) {
    kept_ = 0;
    dropped_ = 0;
    current_.clear();
  }
}

std::vector<PluginDiagnostic> Emitter::end_callback() {
  const std::lock_guard lock{mutex_};
  if (depth_ == 0 || --depth_ > 0) {
    return {};
  }
  if (dropped_ > 0) {
    ++depth_;  // keep the closing record in this callback's list
    record_locked(make(codes::kDiagDropped, std::to_string(dropped_) + " more diagnostics from plugin " + id_ +
                                                " in one callback were dropped (limit " +
                                                std::to_string(kMaxDiagnosticsPerCallback) + ")"));
    --depth_;
  }
  return std::exchange(current_, {});
}

std::size_t Emitter::kept() const {
  const std::lock_guard lock{mutex_};
  return kept_;
}

std::size_t Emitter::dropped() const {
  const std::lock_guard lock{mutex_};
  return dropped_;
}

}  // namespace hefesto::plugin::diag
