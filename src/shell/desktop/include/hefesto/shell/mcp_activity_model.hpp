// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP Activity panel (board docs/design/mockups/AgentMCP.dc.html pins
// 7-9; capability agent-mcp-server "Desktop approval and activity", "Audit
// log and provenance"; Q-AGENT-27, -31; design D12, D19):
//   - the calls of MCP clients read from the project's audit log,
//     `<project>/.hefesto/mcp/audit/<YYYY-MM-DD>[.<n>].jsonl` (JSON Lines,
//     written by mcp::safety::AuditLog), newest first: time, client, tool,
//     class, approval, outcome, duration;
//   - a filter (text over client, tool and codes; class; problems only);
//   - one call's detail: arguments (pretty JSON), diagnostic codes, cells
//     changed, the undo step name, the session, connection and request id;
//   - Export range: the records between two UTC times as JSON Lines.
// The audit files are inside the project folder, so they are crafted input
// for a downloaded project: the reader keeps fixed limits (McpActivityLimits)
// and skips what is over them or malformed, counting it.
//
// Toolkit-free and unit-tested (tests/unit/mcp/shell/). Owner: SHELL.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/shell/design_tokens.hpp"

namespace hefesto::shell::mcp {

/// The reader's limits on the audit files.
struct McpActivityLimits {
  std::size_t max_files = 100;                             // the newest files by name
  std::uint64_t max_file_bytes = std::uint64_t{64} << 20;  // AuditLog rotates at 64 MiB
  std::size_t max_line = (std::size_t{64} << 10) + 1024;   // a record is cut at 64 KiB
  std::size_t max_records = 10'000;                        // the newest kept
};

/// One audit record as the panel uses it.
struct ActivityRecord {
  std::string time;        // "2026-12-05T14:03:11.204Z"
  std::string kind;        // tool, resource, initialize, exit, session-start
  std::string session;
  std::string client;      // name, and " <version>" when recorded
  std::string id;          // the request id's JSON text
  std::string tool;        // the tool, or the method for other kinds
  std::string cls;         // read, edit, run ("" for other kinds)
  std::string approval;    // as recorded, else derived (approval_of)
  std::string outcome;     // ok, error, cancelled, deadline, refused
  std::vector<std::string> codes;
  std::vector<std::string> cells_changed;
  std::int64_t duration_ms = 0;
  std::string arguments;   // pretty JSON ("" when none)
  std::string undo_step;   // "MCP paint (claude-code)" for an edit that changed cells
  bool truncated = false;
  std::string line;        // the record's text as written (for export)
};

/// The records read, oldest first, and what was skipped.
struct ActivityLoad {
  std::vector<ActivityRecord> records;
  std::size_t skipped_lines = 0;  // malformed or over max_line
  std::size_t files = 0;
  bool capped = false;            // older records dropped by a limit
};

/// One audit line; nullopt when it is not a JSON object.
[[nodiscard]] std::optional<ActivityRecord> parse_activity_line(std::string_view line);

/// The approval of a record without an `approval` member: "denied"
/// (MCP-TOOL-005), "timed out" (MCP-TOOL-006), "not asked" for read calls,
/// else "" (unknown: the record predates the desktop approver).
[[nodiscard]] std::string approval_of(const ActivityRecord& record);

/// Reads the audit folder of `project` under `limits`.
[[nodiscard]] ActivityLoad load_activity(platform::FileSystem& fs, const platform::Path& project,
                                         const McpActivityLimits& limits = {});

struct ActivityFilter {
  std::string text;                // case-insensitive, over client, tool and codes
  std::optional<std::string> cls;  // read, edit, run
  bool problems_only = false;      // outcome other than ok, or an approval not given

  friend bool operator==(const ActivityFilter&, const ActivityFilter&) = default;
};

/// One row of the list.
struct ActivityRow {
  std::size_t record = 0;  // index into records()
  std::string time;        // "14:03:11" (UTC)
  std::string client;
  std::string tool;
  std::string cls;
  std::string approval;    // "—" when unknown
  std::string outcome;     // "● ok", "■ error MCP-TOOL-003", "▲ denied"
  StatusKind kind = StatusKind::success;
  std::string duration;    // "12 ms", "1.4 s"

  friend bool operator==(const ActivityRow&, const ActivityRow&) = default;
};

/// The detail of one call.
struct ActivityDetail {
  std::string title;  // "paint · claude-code · 14:03:11"
  std::vector<std::pair<std::string, std::string>> fields;  // label, value
  std::string arguments;
  std::vector<std::string> diagnostics;  // codes, one per line
  std::vector<std::string> cells_changed;
};

class McpActivityModel {
 public:
  void set_records(ActivityLoad load);
  void set_filter(ActivityFilter filter);

  [[nodiscard]] const std::vector<ActivityRecord>& records() const noexcept { return load_.records; }
  /// Calls (tool and resource records) matching the filter, newest first.
  [[nodiscard]] std::vector<ActivityRow> rows() const;
  [[nodiscard]] std::optional<ActivityDetail> detail(std::size_t record) const;
  /// "142 calls · 3 lines skipped" (the panel's footer).
  [[nodiscard]] std::string footer() const;
  /// The records with `from` <= time <= `to` (UTC ISO text, compared as
  /// text; an empty bound is open), oldest first, one JSON line each.
  [[nodiscard]] std::string export_range(std::string_view from, std::string_view to) const;

 private:
  [[nodiscard]] bool matches(const ActivityRecord& r) const;

  ActivityLoad load_;
  ActivityFilter filter_;
};

/// "12 ms", "1.4 s", "2 min 3 s".
[[nodiscard]] std::string duration_text(std::int64_t ms);

}  // namespace hefesto::shell::mcp
