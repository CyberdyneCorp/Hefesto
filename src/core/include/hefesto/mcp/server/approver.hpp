// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The approval hook of the call path (capability agent-mcp-server "Desktop
// approval and activity"; design D4, D12, Q-AGENT-19). The registry asks
// the approver before an `edit` or `run` call runs. The desktop shell
// implements it with the approval card (120 s, then denied); headless
// sessions use AlwaysAllowApprover: the MCP client is the human in the
// loop there, and the grant still applies.
//
// Owner: PROTO (m11-agent-mcp-server design D3, D4 as landed).

#pragma once

#include <chrono>
#include <cstdint>
#include <string>

#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/tools/grant.hpp"

namespace hefesto::mcp {

struct ApprovalRequest {
  std::string client;  // clientInfo.name
  std::string tool;
  tools::ToolClass cls = tools::ToolClass::edit;
  Json arguments;      // as received
};

enum class Decision : std::uint8_t { allow, deny, timeout };

class Approver {
 public:
  Approver() = default;
  Approver(const Approver&) = delete;
  Approver& operator=(const Approver&) = delete;
  virtual ~Approver() = default;

  /// Blocks until the user answers or `timeout` passes (then `timeout`).
  [[nodiscard]] virtual Decision ask(const ApprovalRequest& request, std::chrono::seconds timeout) = 0;
};

/// Headless: every call is allowed.
class AlwaysAllowApprover final : public Approver {
 public:
  [[nodiscard]] Decision ask(const ApprovalRequest&, std::chrono::seconds) override { return Decision::allow; }
};

/// Q-AGENT-19: an unanswered approval card denies after 120 s.
inline constexpr std::chrono::seconds kApprovalTimeout{120};

}  // namespace hefesto::mcp
