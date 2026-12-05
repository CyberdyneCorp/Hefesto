// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// CallContext: commands with origin `agent`, stops between commands
// (design D7, D8, Q-AGENT-14, Q-AGENT-21).
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/call_context.hpp"

#include <utility>

#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/mcp/codes.hpp"

namespace hefesto::mcp::tools {

const Limits& CallContext::effective_limits() const {
  static const Limits kDefaults;
  return limits != nullptr ? *limits : kDefaults;
}

Clock& CallContext::effective_clock() const {
  return clock != nullptr ? *clock : steady_clock();
}

bool CallContext::stopped() {
  if (cancel == nullptr) {
    return false;
  }
  if (!cancel->stopped() && deadline.at != Clock::time_point{} && deadline.passed(effective_clock())) {
    cancel->request(StopReason::deadline);
  }
  return cancel->stopped();
}

bool CallContext::commit() {
  return !stopped() && (cancel == nullptr || cancel->commit());
}

StopReason CallContext::stop_reason() const noexcept {
  return cancel != nullptr ? cancel->reason() : StopReason::none;
}

cmd::CommandResult CallContext::run(std::string name, std::vector<std::string> args) {
  if (stopped()) {
    return cmd::CommandResult::failure(
        stop_reason() == StopReason::deadline
            ? diag::make(codes::kTimeLimit, "The call reached its time limit.")
            : diag::make(codes::kCancelled, "The call was cancelled."));
  }
  if (dispatcher == nullptr) {
    return cmd::CommandResult::failure(
        diag::make(diag::codes::kCmdSession, "No editor session: the command '" + name + "' cannot run."));
  }
  cmd::Invocation invocation;
  invocation.name = std::move(name);
  invocation.args = std::move(args);
  invocation.origin = cmd::Origin::agent;
  return dispatcher->execute(invocation);
}

}  // namespace hefesto::mcp::tools
