// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The log viewer model (capability digital-flow-results "Log viewer";
// design D10). A log of at most 64 MiB is loaded whole; a larger one opens
// in paged mode through a line index built incrementally in one pass (an
// 8-byte offset every 4,096 lines), so memory stays bounded whatever the
// file size. Following a growing file extends the index from where it
// stopped. Lines filter by severity (from warning.log / error.log line sets
// and the tool prefixes `[WARNING`, `[ERROR`, `Warning:`, `Error:`) and by
// text. Reading never starts a process.
//
// Owner: RESULTS.

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/results/limits.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::results {

/// Random access to the bytes of a log (a file on disk, or memory in tests).
class RangeSource {
 public:
  RangeSource() = default;
  RangeSource(const RangeSource&) = delete;
  RangeSource& operator=(const RangeSource&) = delete;
  virtual ~RangeSource() = default;
  /// The current size (a followed file grows).
  [[nodiscard]] virtual std::uint64_t size() = 0;
  /// Up to `length` bytes from `offset` (fewer at the end).
  [[nodiscard]] virtual diag::Outcome<std::string> read(std::uint64_t offset, std::size_t length) = 0;
};

/// A local file read in ranges (never loaded whole).
[[nodiscard]] diag::Outcome<std::unique_ptr<RangeSource>> open_file_range(const platform::Path& path);
/// Bytes in memory (tests and small logs).
[[nodiscard]] std::unique_ptr<RangeSource> memory_range(std::string bytes);

enum class LogSeverity : std::uint8_t { info, warning, error };

/// The severity of one line: in `errors` / `warnings` (the run's error.log
/// and warning.log lines), else by its tool prefix.
[[nodiscard]] LogSeverity classify_line(std::string_view line, const std::set<std::string, std::less<>>* warnings,
                                        const std::set<std::string, std::less<>>* errors);

/// Incremental line index: one offset every `stride` lines.
class LogIndex {
 public:
  explicit LogIndex(std::size_t stride = 4096) : stride_(stride == 0 ? 1 : stride) {}
  /// Indexes up to `max_bytes` more bytes from where it stopped; returns
  /// true when it reached the current end of `source`.
  diag::Outcome<bool> extend(RangeSource& source, std::uint64_t max_bytes = UINT64_MAX);
  /// Complete lines indexed so far (a last line without LF counts once the
  /// end of file is reached).
  [[nodiscard]] std::uint64_t lines() const noexcept;
  /// Lines [first, first + count) (without their LF).
  diag::Outcome<std::vector<std::string>> page(RangeSource& source, std::uint64_t first, std::size_t count) const;
  /// Bytes the index holds (8 per checkpoint).
  [[nodiscard]] std::size_t memory_bytes() const noexcept { return checkpoints_.capacity() * sizeof(std::uint64_t); }
  [[nodiscard]] std::uint64_t indexed_bytes() const noexcept { return scanned_; }

 private:
  std::size_t stride_;
  std::vector<std::uint64_t> checkpoints_{0};  // offset of line k * stride_
  std::uint64_t newline_count_ = 0;
  std::uint64_t scanned_ = 0;
  bool partial_last_ = false;  // bytes after the last LF at the scanned end
};

struct LogFilter {
  std::set<LogSeverity> severities;  // empty: all
  std::string text;                  // substring; empty: all
};

struct LogLine {
  std::uint64_t number = 0;  // 1-based
  LogSeverity severity = LogSeverity::info;
  std::string text;
  friend bool operator==(const LogLine&, const LogLine&) = default;
};

/// One opened log.
class LogView {
 public:
  /// Opens `source`: whole when its size is at most the paged threshold,
  /// paged above it.
  static diag::Outcome<LogView> open(std::unique_ptr<RangeSource> source, const ResultLimits& limits = {});

  [[nodiscard]] bool paged() const noexcept { return paged_; }
  [[nodiscard]] std::uint64_t line_count() const noexcept;
  /// Re-reads the end of a growing file (follow mode); returns the number of
  /// new lines.
  diag::Outcome<std::uint64_t> follow();
  /// Lines [first, first + count), 0-based, unfiltered.
  diag::Outcome<std::vector<LogLine>> page(std::uint64_t first, std::size_t count);
  /// Up to `max` lines matching `filter`, starting at line `from` (0-based).
  diag::Outcome<std::vector<LogLine>> find(const LogFilter& filter, std::uint64_t from, std::size_t max);
  /// The severity sets (warning.log and error.log lines).
  void set_severity_sets(std::set<std::string, std::less<>> warnings, std::set<std::string, std::less<>> errors);
  /// Bytes this view holds besides the page it returns (whole text or index).
  [[nodiscard]] std::size_t memory_bytes() const noexcept;

 private:
  LogView() = default;
  [[nodiscard]] LogLine make_line(std::uint64_t number, std::string text) const;

  std::unique_ptr<RangeSource> source_;
  bool paged_ = false;
  std::string whole_;                // whole mode: the text
  std::vector<std::size_t> starts_;  // whole mode: line starts
  LogIndex index_;
  std::set<std::string, std::less<>> warnings_;
  std::set<std::string, std::less<>> errors_;
  ResultLimits limits_;
};

/// The lines of a small log as a set (warning.log, error.log), capped by
/// the Q-DIGITAL-78 limit.
[[nodiscard]] std::set<std::string, std::less<>> line_set(std::string_view text, const ResultLimits& limits = {});

}  // namespace hefesto::digital::results
