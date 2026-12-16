// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop approver and the approval audit decorator
// (mcp_desktop_approver.hpp). Owner: SHELL.

#include "hefesto/shell/mcp_desktop_approver.hpp"

#include <utility>

namespace hefesto::shell::mcp {

McpConnectionApprover::McpConnectionApprover(McpApprovalModel& model, const hefesto::mcp::Clock& clock,
                                             std::string connection_id, std::function<void()> pump)
    : model_(model), clock_(clock), connection_id_(std::move(connection_id)), pump_(std::move(pump)) {}

ApprovalLabel McpConnectionApprover::wait_for_answer(std::uint64_t ticket, std::chrono::seconds timeout) {
  const auto backstop = std::chrono::steady_clock::now() + timeout + kBackstopSlack;
  for (;;) {
    (void)model_.expire(clock_.now());
    if (const auto answer = model_.result(ticket)) return *answer;
    if (std::chrono::steady_clock::now() >= backstop) {
      model_.give_up(ticket, clock_.now());
      continue;  // the next result() reads the timed-out answer
    }
    if (pump_) {
      pump_();  // one frame: the card is drawn and its buttons take clicks
    } else {
      (void)model_.wait(ticket, kWaitSlice);
    }
  }
}

hefesto::mcp::Decision McpConnectionApprover::ask(const hefesto::mcp::ApprovalRequest& request,
                                                  std::chrono::seconds timeout) {
  const McpApprovalModel::Posted posted = model_.post(connection_id_, request, clock_.now(), timeout);
  const ApprovalLabel label = posted.immediate ? *posted.immediate : wait_for_answer(posted.ticket, timeout);
  {
    const std::lock_guard lock{mutex_};
    last_ = label;
  }
  return decision_of(label);
}

std::optional<ApprovalLabel> McpConnectionApprover::take_last() {
  const std::lock_guard lock{mutex_};
  return std::exchange(last_, std::nullopt);
}

McpApprovalAuditSink::McpApprovalAuditSink(hefesto::mcp::AuditSink& inner, McpConnectionApprover& approver)
    : inner_(inner), approver_(approver) {}

void annotate_approval(hefesto::mcp::AuditRecord& record, std::optional<ApprovalLabel> label) {
  if (record.kind != "tool") return;
  if (!label && record.tool_class == "read") label = ApprovalLabel::not_asked;
  if (!label) return;
  if (!record.extra.is_object()) record.extra = hefesto::mcp::Json::object();
  record.extra["approval"] = std::string{approval_label_text(*label)};
}

diag::Status McpApprovalAuditSink::append(const hefesto::mcp::AuditRecord& record) {
  if (record.kind != "tool") return inner_.append(record);
  hefesto::mcp::AuditRecord annotated = record;
  annotate_approval(annotated, approver_.take_last());
  return inner_.append(annotated);
}

}  // namespace hefesto::shell::mcp
