// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The resource subscriptions of one connection (capability
// agent-mcp-server "Resources", scenarios "Subscribed cell changes" and
// "Cell list changes"; design D11; Q-AGENT-25, Q-AGENT-59; task 8.4).
//
// A per-connection set of subscribed URIs (kept by canonical form, sent
// back as the client wrote them) and the coalescing window: the first
// change a ResourceProvider reports opens a window of 500 ms on the
// server's Clock; changes inside it are folded together; when it has run
// out, take() hands the server everything to send, at most one
// `notifications/resources/updated` per URI and one
// `notifications/resources/list_changed` per window. Commands report on
// the session's thread, the server takes on its own: every member is
// guarded by one mutex.
//
// A connection holds at most kMaxSubscriptions URIs (a crafted-input limit
// in both magic-compat settings; one more answers MCP-RES-002).
//
// Owner: RES (m11-agent-mcp-server round 2, workstream RUN-RES).

#pragma once

#include <chrono>
#include <cstddef>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/server/call_control.hpp"
#include "hefesto/mcp/server/resource_provider.hpp"

namespace hefesto::mcp {

/// The coalescing window of resource notifications (Q-AGENT-25).
inline constexpr std::chrono::milliseconds kCoalesceWindow{500};
/// Subscribed URIs per connection.
inline constexpr std::size_t kMaxSubscriptions = 1'000;

class Subscriptions final : public ResourceListener {
 public:
  explicit Subscriptions(Clock& clock, std::chrono::milliseconds window = kCoalesceWindow,
                         std::size_t max = kMaxSubscriptions);

  /// Subscribes `uri` under its canonical form (again: no change).
  /// MCP-RES-002 when the connection holds the maximum already.
  [[nodiscard]] diag::Status add(const std::string& canonical, const std::string& uri);
  /// Ends the subscription of `canonical` and drops its fingerprint
  /// (unknown: nothing happens).
  void remove(const std::string& canonical);
  [[nodiscard]] std::size_t size() const;

  /// ResourceListener (the session's thread).
  void resources_changed(const std::vector<std::string>& uris, bool list_changed) override;

  /// True when a window is open and has run out.
  [[nodiscard]] bool due() const;

  /// What one window collected.
  struct Batch {
    std::vector<std::string> updated;  // URIs as the client subscribed them, in canonical order
    bool list_changed = false;
  };
  /// Closes the window: the subscribed URIs among those reported changed or
  /// in `also` (refresh's findings, canonical) and the list flag (or
  /// `list_also`). Clears what it returns.
  [[nodiscard]] Batch take(const std::vector<std::string>& also = {}, bool list_also = false);

  /// The fingerprints refresh() compares. Only jobs of the session's call
  /// queue (subscribe, unsubscribe, the refresh job) touch them, one at a time.
  [[nodiscard]] RefreshState& refresh_state() noexcept { return state_; }

 private:
  void open_window_locked();

  Clock& clock_;
  std::chrono::milliseconds window_;
  std::size_t max_;
  mutable std::mutex mutex_;
  std::map<std::string, std::string, std::less<>> subscribed_;  // canonical -> as sent
  std::set<std::string, std::less<>> changed_;                  // canonical URIs reported
  bool list_changed_ = false;
  std::optional<Clock::time_point> opened_;
  RefreshState state_;
};

}  // namespace hefesto::mcp
