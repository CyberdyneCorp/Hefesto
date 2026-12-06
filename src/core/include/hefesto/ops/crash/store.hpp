// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The crash report store (capability hefesto-product-operations "Crash
// report storage and preview"; openspec/changes/m13-operations design D6,
// Q-TAPEOUT-130, -153), in <app state>/CrashReports/:
//   pending/<id>.raw   raw records written by the crash handler
//   pending/<id>.json  reports built from them at the next launch
//   sent.log           "<id> <YYYY-MM-DD>" per sent report, kept 90 days, 1 MiB
// At most 20 reports are pending; the oldest (by report time, then id) are
// deleted first.
//
// Owner: CRASH.

#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/ops/crash/report.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::ops::crash {

inline constexpr std::size_t kPendingCap = 20;
inline constexpr std::size_t kSentLogLimit = 1024 * 1024;
inline constexpr int kSentRetentionDays = 90;

/// True for a report id: 32 lower-case hexadecimal digits.
[[nodiscard]] bool is_report_id(std::string_view id) noexcept;

/// One pending report, as `crashreport list` prints it.
struct ReportSummary {
  std::string id;
  std::string time;     // UTC, RFC 3339
  std::string process;  // hefesto, hefesto-cli, hefesto-simd
  std::string signal;

  friend bool operator==(const ReportSummary&, const ReportSummary&) = default;
};

class Store {
 public:
  /// `crash_dir` is <app state>/CrashReports.
  Store(platform::FileSystem& fs, platform::Path crash_dir);

  /// True when a live process holds the raw record at the path (its crash
  /// handler keeps an exclusive lock on it: platform_ops::record_in_use).
  using InUse = std::function<bool(const platform::Path&)>;
  /// Without it every record counts as not held.
  void set_in_use(InUse in_use);

  /// Builds a report from each raw record but `own_id`'s (this process's
  /// open record) and those a live process holds (set_in_use): a valid
  /// record becomes <id>.json and its raw file is deleted; an invalid one
  /// is deleted with its OPS-CRASH code; an empty one (a process killed
  /// without a crash) is left alone until it is a day old. Then applies the
  /// cap of 20. Returns the diagnostics.
  [[nodiscard]] std::vector<diag::Diagnostic> process_pending(const BuildInfo& build, const Symbolizer& symbolizer,
                                                              std::string_view own_id);

  /// Stores a built report and applies the cap.
  [[nodiscard]] std::vector<diag::Diagnostic> add(std::string_view id, std::string_view json);

  /// Pending reports, oldest first.
  [[nodiscard]] diag::Outcome<std::vector<ReportSummary>> list();
  /// The exact bytes of a pending report (OPS-CRASH-005 when absent).
  [[nodiscard]] diag::Outcome<std::string> show(std::string_view id);
  [[nodiscard]] diag::Status remove(std::string_view id);
  [[nodiscard]] diag::Status remove_all();
  /// Deletes a sent report and keeps its id in sent.log with `now`'s date.
  [[nodiscard]] diag::Status mark_sent(std::string_view id, std::chrono::system_clock::time_point now);
  /// The ids in sent.log.
  [[nodiscard]] std::vector<std::string> sent_ids();
  /// Drops sent.log lines older than 90 days, then keeps the newest lines
  /// that fit in 1 MiB (OPS-CRASH-007 when it truncates).
  [[nodiscard]] std::vector<diag::Diagnostic> prune(std::chrono::system_clock::time_point now);

 private:
  [[nodiscard]] platform::Path pending_dir() const;
  [[nodiscard]] platform::Path report_path(std::string_view id) const;
  [[nodiscard]] std::vector<diag::Diagnostic> enforce_cap();
  void remove_if_stale(const platform::Path& path);
  void process_one(const std::string& id, const platform::Path& path, const BuildInfo& build,
                   const Symbolizer& symbolizer, std::vector<diag::Diagnostic>& out);
  [[nodiscard]] diag::Outcome<std::vector<ReportSummary>> summaries();

  platform::FileSystem& fs_;
  platform::Path dir_;
  InUse in_use_;
};

}  // namespace hefesto::ops::crash
