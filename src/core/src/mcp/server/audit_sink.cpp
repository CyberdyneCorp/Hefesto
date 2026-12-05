// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// MemoryAuditSink (tests and fuzz targets; SAFETY's AuditLog is the real
// sink).
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include "hefesto/mcp/server/audit_sink.hpp"

#include "hefesto/mcp/codes.hpp"

namespace hefesto::mcp {

diag::Status MemoryAuditSink::append(const AuditRecord& record) {
  if (failing_) {
    return diag::make(codes::kAuditNotWritable, "The audit log cannot be written (test sink set to fail).");
  }
  records_.push_back(record);
  if (on_append) {
    on_append(record);
  }
  return diag::Done{};
}

}  // namespace hefesto::mcp
