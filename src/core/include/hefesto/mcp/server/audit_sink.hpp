// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The audit hook of the server and the registry (capability
// agent-mcp-server "Audit log and provenance"; design D12, Q-AGENT-27).
// SAFETY's AuditLog (JSON Lines in <project>/.hefesto/mcp/audit/) implements
// AuditSink; the core calls it synchronously before each tools/call
// response. A failed append stops `edit` and `run` calls (MCP-SAFETY-004):
// the registry refuses them while writable() is false.
//
// Owner: PROTO (m11-agent-mcp-server design D3, D4 as landed).

#pragma once

#include <chrono>
#include <functional>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/json/json.hpp"

namespace hefesto::mcp {

/// One audit record. The sink adds the time and serializes it.
struct AuditRecord {
  /// "initialize", "tool", "resource" or "exit".
  std::string kind;
  std::string session_id;
  std::string client;          // clientInfo.name
  std::string request_id;      // the JSON text of the id ("" for none)
  std::string tool;            // kind "tool"
  std::string tool_class;      // "read", "edit", "run"
  Json arguments;              // the call's arguments as received (null otherwise)
  /// "ok", "error", "cancelled", "deadline", "refused".
  std::string outcome;
  std::vector<std::string> codes;          // the diagnostics' codes
  std::vector<std::string> cells_changed;  // edit and run calls
  std::chrono::milliseconds duration{0};
  Json extra;  // kind-specific members, e.g. the requested protocol version
};

class AuditSink {
 public:
  AuditSink() = default;
  AuditSink(const AuditSink&) = delete;
  AuditSink& operator=(const AuditSink&) = delete;
  virtual ~AuditSink() = default;

  /// Writes `record` before the response is sent; an error is
  /// MCP-SAFETY-004.
  [[nodiscard]] virtual diag::Status append(const AuditRecord& record) = 0;
  /// False after a failed append: edit and run calls are refused.
  [[nodiscard]] virtual bool writable() const = 0;
};

/// A sink that keeps the records in memory (tests, fuzz targets).
class MemoryAuditSink final : public AuditSink {
 public:
  [[nodiscard]] diag::Status append(const AuditRecord& record) override;
  [[nodiscard]] bool writable() const override { return !failing_; }

  /// Makes later appends fail (tests of MCP-SAFETY-004).
  void fail_from_now() noexcept { failing_ = true; }
  /// Called with each record after it was stored (a test hook: the window
  /// between a call's commit and its response).
  std::function<void(const AuditRecord&)> on_append;
  [[nodiscard]] const std::vector<AuditRecord>& records() const noexcept { return records_; }

 private:
  std::vector<AuditRecord> records_;
  bool failing_ = false;
};

}  // namespace hefesto::mcp
