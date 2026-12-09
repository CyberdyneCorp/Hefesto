// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The hefesto-crash/1 report (capability hefesto-product-operations "Opt-in
// crash reporting", "Crash report storage and preview"; openspec/changes/
// m13-operations design D2, D6, Q-TAPEOUT-128, -132; schema
// assets/ops/schemas/crash-report-1.json). Allow-list by construction: the
// builder writes only typed fields of the raw record and of BuildInfo; the
// free strings are the OS and GPU strings, module basenames, Hefesto's own
// symbol names and diagnostic code names from the code table. Field order
// and number formatting are fixed, so the preview shows the exact bytes
// that would be sent.
//
// Owner: CRASH.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/ops/crash/raw_record.hpp"

namespace hefesto::ops::crash {

/// Cap of a report (Q-TAPEOUT-153).
inline constexpr std::size_t kReportLimit = 256 * 1024;

/// What the next launch adds to the raw record.
struct BuildInfo {
  std::string app_version;
  std::string commit;
  std::string build_type;
  std::string os_name;
  std::string os_version;
  std::string arch;
  std::string gpu_device;
  std::string gpu_driver;
};

/// This build's version, commit and build type (OS and GPU strings empty).
[[nodiscard]] BuildInfo this_build();

/// Names a frame inside one of Hefesto's own modules (platform: dladdr in
/// the running process, only for a record of the same build).
class Symbolizer {
 public:
  Symbolizer() = default;
  Symbolizer(const Symbolizer&) = delete;
  Symbolizer& operator=(const Symbolizer&) = delete;
  virtual ~Symbolizer() = default;

  [[nodiscard]] virtual std::optional<std::string> symbol(std::string_view module, std::uint64_t offset) const = 0;
};

/// Names nothing.
class NullSymbolizer final : public Symbolizer {
 public:
  [[nodiscard]] std::optional<std::string> symbol(std::string_view /*module*/,
                                                  std::uint64_t /*offset*/) const override {
    return std::nullopt;
  }
};

/// True for Hefesto's own binaries: hefesto, hefesto-cli, hefesto-simd and
/// libhefesto_* (only their frames get a symbol).
[[nodiscard]] bool is_hefesto_module(std::string_view basename) noexcept;

/// The index of `code` in diag::code_table(); nullopt for an unknown code.
[[nodiscard]] std::optional<std::uint32_t> code_index(std::string_view code) noexcept;

/// The report's name of a CrashKind: "SIGSEGV", "SIGBUS", "SIGILL",
/// "SIGFPE", "SIGABRT", "SIGTRAP", "uncaught-exception" ("unknown" otherwise).
[[nodiscard]] std::string_view crash_kind_name(std::int32_t kind) noexcept;

/// The report of `record` as the exact bytes that are stored, shown and
/// sent: one line of JSON. `report_id` is the record's id (32 lower-case
/// hexadecimal digits). Fails with OPS-CRASH-004 over kReportLimit.
[[nodiscard]] diag::Outcome<std::string> build_report(const RawRecord& record, const BuildInfo& build,
                                                      const Symbolizer& symbolizer, std::string_view report_id);

}  // namespace hefesto::ops::crash
