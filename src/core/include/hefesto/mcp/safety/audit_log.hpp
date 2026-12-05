// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP audit log (capability agent-mcp-server "Audit log and provenance";
// Q-AGENT-27; openspec/changes/m11-agent-mcp-server design D12):
//   - one JSON Lines record per message the server handles, appended to
//     `<project>/.hefesto/mcp/audit/<YYYY-MM-DD>.jsonl` (UTC date) before the
//     response is written;
//   - every string of a record's `arguments` cut to 4 KiB and the record to
//     64 KiB, with `"truncated":true`;
//   - files rotate at 64 MiB (`<date>.<n>.jsonl`, n = 1, 2, ...) and files
//     older than the retention (user setting `mcp-audit-retention-days`,
//     default 90) are deleted when the log opens;
//   - open() writes a `session-start` record and fails with MCP-SAFETY-004
//     when it cannot; a later write failure makes writable() false, after which
//     the registry refuses `edit` and `run` calls (MCP-SAFETY-004)
//     while `read` calls go on.
//
// Owner: SAFETY (design D3).

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/server/audit_sink.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::mcp::safety {

struct AuditLimits {
  std::size_t max_string = std::size_t{4} << 10U;    // per argument string
  std::size_t max_record = std::size_t{64} << 10U;   // per record (its JSON line)
  std::uint64_t max_file = std::uint64_t{64} << 20U; // then rotate
};

struct AuditOptions {
  platform::Path project;            // the project folder
  std::string session_id;
  std::string transport = "stdio";   // stdio or desktop
  int retention_days = 90;           // mcp-audit-retention-days
  AuditLimits limits;
  /// The clock (tests set it); default: std::chrono::system_clock::now.
  std::function<std::chrono::system_clock::time_point()> now;
};

/// The retention in days from the setting's text: a whole number from 1 to
/// 36500; anything else gives the default 90.
[[nodiscard]] int parse_retention_days(std::string_view text) noexcept;

/// The JSON object written for one record of the server or the registry:
/// time and session first, then `method` (tools/call, resources/read,
/// initialize; none for an exit record), `transport`, `client` (name, and
/// version when the record's extra members carry `clientVersion`), `id`,
/// `tool`, `class`, `arguments`, `outcome`, `codes`, `cells_changed`,
/// `duration_ms` and the record's extra members.
[[nodiscard]] nlohmann::ordered_json audit_json(const AuditRecord& record, std::string_view transport);

class AuditLog final : public AuditSink {
 public:
  /// Creates the audit folder, deletes files past the retention and writes
  /// the `session-start` record. MCP-SAFETY-004 when that fails. `fs` must
  /// outlive the log; it is the session's plain file system (the audit log
  /// is Hefesto's own record, not a tool write, so it is neither sandboxed
  /// nor redirected by scratch mode).
  [[nodiscard]] static diag::Outcome<std::unique_ptr<AuditLog>> open(platform::FileSystem& fs, AuditOptions options);

  /// Appends one record (a JSON object). `time` and `session` are added
  /// first when absent; `arguments` strings and the record are cut to the
  /// limits. False (and writable() false from then on) when the write fails.
  bool append_json(nlohmann::ordered_json record);

  // AuditSink: MCP-SAFETY-004 when the write fails.
  [[nodiscard]] diag::Status append(const AuditRecord& record) override;
  [[nodiscard]] bool writable() const override;

  /// The folder holding the log files.
  [[nodiscard]] const platform::Path& folder() const noexcept { return folder_; }
  /// The file the next record goes to.
  [[nodiscard]] platform::Path current_file();

  /// The record's text as written: one line without the newline, cut to the
  /// limits (exposed for tests).
  [[nodiscard]] static std::string render(nlohmann::ordered_json record, const AuditLimits& limits);

  /// UTC `YYYY-MM-DDTHH:MM:SS.mmmZ`.
  [[nodiscard]] static std::string utc_time(std::chrono::system_clock::time_point time);

 private:
  AuditLog(platform::FileSystem& fs, AuditOptions options);

  void prune();
  [[nodiscard]] std::chrono::system_clock::time_point now() const;

  platform::FileSystem& fs_;
  AuditOptions options_;
  platform::Path folder_;
  mutable std::mutex mutex_;
  bool failed_ = false;
};

}  // namespace hefesto::mcp::safety
