// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The approval card (board docs/design/mockups/AgentMCP.dc.html pin 5;
// capability agent-mcp-server "Desktop approval and activity", scenarios
// "User denies a paint", "Unattended card", "Approve without asking";
// Q-AGENT-19; design D12, D20):
//   - a non-modal card above the canvas for each `edit` or `run` call that
//     needs the user: "<client> wants to <tool>", the class, a one-line
//     summary of the arguments (cell, layers, region in µm, counts), Allow
//     once, Allow this tool for this connection, Deny;
//   - no answer within 120 s denies as timed out (MCP-TOOL-006); the
//     countdown runs from the moment the card is in front, on the clock the
//     caller passes (a test's fake clock);
//   - further requests wait in order behind the card ("+2 waiting");
//   - "Allow for this connection" answers later requests of that tool on
//     that connection at once; Approve without asking answers every request
//     at once; neither shows a card.
// The model is shared by the connections' server threads (post, result,
// wait) and the UI thread (view, choose, expire), under one mutex; drawing
// never waits on a call.
//
// Toolkit-free and unit-tested (tests/unit/mcp/shell/). Owner: SHELL.

#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/mcp/server/approver.hpp"
#include "hefesto/mcp/server/call_control.hpp"
#include "hefesto/shell/design_tokens.hpp"

namespace hefesto::shell::mcp {

/// How a request was answered (the activity panel's Approval column).
enum class ApprovalLabel : std::uint8_t {
  allowed_once,
  allowed_for_connection,  // this choice, or a standing grant from it
  denied,
  timed_out,
  without_asking,
  not_asked,  // read calls
};

/// "allowed once", "allowed for this connection", "denied", "timed out",
/// "without asking", "not asked".
[[nodiscard]] std::string_view approval_label_text(ApprovalLabel label) noexcept;
/// The registry's decision for a label.
[[nodiscard]] hefesto::mcp::Decision decision_of(ApprovalLabel label) noexcept;

enum class ApprovalChoice : std::uint8_t { allow_once, allow_for_connection, deny };

/// The one-line summary of a call's arguments: cell, layer(s), counts and
/// region in µm, joined by " · " and cut to 160 characters ("cell inv ·
/// metal1 · 3 rectangles in (0, 0)–(1.5, 2.72) µm").
[[nodiscard]] std::string approval_summary(std::string_view tool, const hefesto::mcp::Json& arguments);

/// "1:54": the time left, never negative.
[[nodiscard]] std::string countdown_text(std::chrono::seconds left);

/// The card in front.
struct ApprovalCardView {
  std::string title;       // "claude-code wants to paint"
  std::string class_text;  // "edit" or "run"
  std::string summary;     // approval_summary
  std::string countdown;   // "1:54"
  std::chrono::seconds left{0};
  StatusKind countdown_kind = StatusKind::info;  // warning in the last 10 s
  std::size_t waiting = 0;  // requests behind this one
  std::string waiting_text; // "+2 waiting" (empty for none)
  std::vector<std::string> actions{"Allow once", "Allow for this connection", "Deny"};
  /// The accessible name: title, summary and time left in one sentence.
  std::string accessible;
};

class McpApprovalModel {
 public:
  using time_point = hefesto::mcp::Clock::time_point;

  /// The ticket of a posted request; `immediate` when no card is needed.
  struct Posted {
    std::uint64_t ticket = 0;
    std::optional<ApprovalLabel> immediate;
  };

  /// A request from `connection_id` (server thread). `timeout` is the card's
  /// limit (hefesto::mcp::kApprovalTimeout from the registry).
  [[nodiscard]] Posted post(std::string connection_id, hefesto::mcp::ApprovalRequest request, time_point now,
                            std::chrono::seconds timeout = hefesto::mcp::kApprovalTimeout);
  /// The answer of `ticket`, once (it is forgotten after it is read).
  [[nodiscard]] std::optional<ApprovalLabel> result(std::uint64_t ticket);
  /// Waits up to `slice` of real time for any answer; true when `ticket` is answered.
  bool wait(std::uint64_t ticket, std::chrono::milliseconds slice);
  /// Answers `ticket` as timed out if it is still waiting (the server
  /// thread's real-time backstop when the UI clock stops).
  void give_up(std::uint64_t ticket, time_point now);

  // --- UI thread ---------------------------------------------------------------------
  [[nodiscard]] std::optional<ApprovalCardView> view(time_point now) const;
  /// Answers the card in front; false when there is none.
  bool choose(ApprovalChoice choice, time_point now);
  /// Answers the front card as timed out once its 120 s passed (and the next
  /// ones, each from the moment it came to the front); the count answered.
  std::size_t expire(time_point now);
  [[nodiscard]] std::size_t pending() const;

  /// The connection closed: its waiting requests are denied and its
  /// standing grants dropped.
  void forget_connection(std::string_view connection_id, time_point now);
  /// Approve without asking (the opt-in's setting while the endpoint runs).
  void set_approve_without_asking(bool on);

 private:
  struct Entry {
    std::uint64_t ticket = 0;
    std::string connection_id;
    hefesto::mcp::ApprovalRequest request;
    std::chrono::seconds timeout{0};
    time_point front_since{};
  };

  void answer_front(ApprovalLabel label, time_point now);  // mutex held

  mutable std::mutex mutex_;
  std::condition_variable answered_;
  std::deque<Entry> queue_;
  std::map<std::uint64_t, ApprovalLabel> answers_;
  std::set<std::pair<std::string, std::string>, std::less<>> standing_;  // (connection, tool)
  std::uint64_t next_ticket_ = 1;
  bool without_asking_ = false;
};

}  // namespace hefesto::shell::mcp
