// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop implementation of hefesto::mcp::Approver (capability
// agent-mcp-server "Desktop approval and activity"; Q-AGENT-19; design D7,
// D12, D20; board docs/design/mockups/AgentMCP.dc.html pin 5):
//   - McpConnectionApprover is the approver of one connection's Server
//     (Server::set_host); ask() posts the request to the shared
//     McpApprovalModel (the card) and waits for the answer: Deny gives
//     Decision::deny (the registry answers MCP-TOOL-005), 120 s without an
//     answer Decision::timeout (MCP-TOOL-006);
//   - while it waits it either pumps frames (`pump`, when the call runs on
//     the UI thread between user commands, design D7: the card is drawn and
//     answered inside the wait, as a running script's Interrupt card is) or
//     waits on the model's condition variable in short slices (a server
//     thread). Drawing never waits on a call;
//   - the countdown and its expiry use the injectable clock; a real-time
//     backstop (the timeout plus 5 s) answers timed out if the UI clock
//     stops, so a call never hangs;
//   - McpApprovalAuditSink wraps the connection's audit sink and writes the
//     answer into each tool record (`"approval": "denied"`, ...; "not asked"
//     for read calls), so the MCP Activity panel shows the approval.
//
// Toolkit-free and unit-tested (tests/unit/mcp/shell/). Owner: SHELL.

#pragma once

#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include "hefesto/mcp/server/approver.hpp"
#include "hefesto/mcp/server/audit_sink.hpp"
#include "hefesto/mcp/server/call_control.hpp"
#include "hefesto/shell/mcp_approval_model.hpp"

namespace hefesto::shell::mcp {

class McpConnectionApprover final : public hefesto::mcp::Approver {
 public:
  /// `clock` and `model` outlive the approver; `pump` draws one frame (may be empty).
  McpConnectionApprover(McpApprovalModel& model, const hefesto::mcp::Clock& clock, std::string connection_id,
                        std::function<void()> pump = {});

  [[nodiscard]] hefesto::mcp::Decision ask(const hefesto::mcp::ApprovalRequest& request,
                                           std::chrono::seconds timeout) override;

  /// The answer of the last ask() not yet taken (the audit decorator reads it once).
  [[nodiscard]] std::optional<ApprovalLabel> take_last();
  [[nodiscard]] const std::string& connection_id() const noexcept { return connection_id_; }

  /// The real-time margin past the timeout before the backstop answers.
  static constexpr std::chrono::seconds kBackstopSlack{5};
  /// One wait slice on a server thread.
  static constexpr std::chrono::milliseconds kWaitSlice{50};

 private:
  [[nodiscard]] ApprovalLabel wait_for_answer(std::uint64_t ticket, std::chrono::seconds timeout);

  McpApprovalModel& model_;
  const hefesto::mcp::Clock& clock_;
  std::string connection_id_;
  std::function<void()> pump_;
  std::mutex mutex_;
  std::optional<ApprovalLabel> last_;
};

/// Writes the approval answer of a `tool` record into it (`"approval":
/// "denied"`, ...): `label`, or "not asked" for a read call without one;
/// other records are left as they are.
void annotate_approval(hefesto::mcp::AuditRecord& record, std::optional<ApprovalLabel> label);

/// The audit sink of one connection: the inner sink's records with the
/// connection's approval answer added to each `tool` record.
class McpApprovalAuditSink final : public hefesto::mcp::AuditSink {
 public:
  McpApprovalAuditSink(hefesto::mcp::AuditSink& inner, McpConnectionApprover& approver);

  [[nodiscard]] diag::Status append(const hefesto::mcp::AuditRecord& record) override;
  [[nodiscard]] bool writable() const override { return inner_.writable(); }

 private:
  hefesto::mcp::AuditSink& inner_;
  McpConnectionApprover& approver_;
};

}  // namespace hefesto::shell::mcp
