// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub of the crash handler: the API is published so the desktop
// can call it; CRASH replaces this file with the handler (tasks.md 5.2).
//
// Owner: CRASH (stub by SCAFFOLD).

#include "hefesto/platform_ops/crash_handler.hpp"

namespace hefesto::platform_ops {

namespace {

class NullCodeSink final : public diag::DiagnosticSink {
 public:
  void emit(const diag::Diagnostic& /*diagnostic*/) override {}
};

}  // namespace

void install_crash_handler(ProcessKind /*kind*/, const CrashConfig& /*config*/) noexcept {}

void uninstall_crash_handler() noexcept {}

std::string current_report_id() {
  return {};
}

void note_code(std::uint32_t /*code_index*/, diag::Severity /*severity*/) noexcept {}

void refresh_modules() noexcept {}

diag::DiagnosticSink& crash_code_sink() noexcept {
  static NullCodeSink sink;
  return sink;
}

}  // namespace hefesto::platform_ops
