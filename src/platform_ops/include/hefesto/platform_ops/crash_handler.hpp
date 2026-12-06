// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The in-process crash handler (capability hefesto-product-operations
// "Opt-in crash reporting", "Crash report storage and preview";
// openspec/changes/m13-operations design D2, D6, Q-TAPEOUT-129).
//
// install_crash_handler opens `<pending_dir>/<id>.raw` and installs an
// async-signal-safe handler for SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT
// and SIGTRAP on a 64 KiB alternate stack, plus a std::terminate hook that
// raises SIGABRT. On a crash it fills one ops::crash::RawRecord (signal,
// backtrace addresses, the module table, the ring of the last 32
// diagnostic codes, times, peak memory) and writes it with one write(),
// then restores the previous handler and re-raises, so the operating
// system's crash reporter, a chained handler and the cell crash backup
// still run and the process dies with the original signal. No allocation,
// lock, stdio or dladdr runs inside the handler.
//
// Installed by hefesto-cli (src/cli/main.cpp), the desktop (src/shell/
// desktop/src/main.cpp, SHELL) and hefesto-simd (round 2).
//
// Owner: CRASH (published by SCAFFOLD).

#pragma once

#include <cstdint>
#include <string>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/ops/ports.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::platform_ops {

using ops::CrashConfig;
using ops::ProcessKind;

/// Installs the handler once per process (a second call is ignored). When
/// the pending folder cannot be created or the record file cannot be
/// opened, no handler is installed and the process runs as before.
void install_crash_handler(ProcessKind kind, const CrashConfig& config) noexcept;

/// Clean exit: restores the previous handlers, closes the record file and
/// deletes it (it is empty).
void uninstall_crash_handler() noexcept;

/// True when a live process's crash handler holds the raw record at `path`
/// (it keeps an exclusive flock on its record until it exits); the Store
/// skips such records (ops::crash::Store::set_in_use).
[[nodiscard]] bool record_in_use(const platform::Path& path) noexcept;

/// The id of this process's record ("" when no handler is installed).
[[nodiscard]] std::string current_report_id();

/// One diagnostic code into the lock-free ring (code index and severity only).
void note_code(std::uint32_t code_index, diag::Severity severity) noexcept;

/// Re-reads the module table (call after loading a shared library).
void refresh_modules() noexcept;

/// A sink that feeds every diagnostic's code into the ring (never its text).
[[nodiscard]] diag::DiagnosticSink& crash_code_sink() noexcept;

}  // namespace hefesto::platform_ops
