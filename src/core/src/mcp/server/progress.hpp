// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private: the progress sink of one call (design D7, Q-AGENT-22): it sends
// `notifications/progress` with the request's token at most once per
// interval, with a strictly increasing `progress`, and nothing once closed
// (closed before the response is written, under the same lock).
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#pragma once

#include <functional>
#include <mutex>
#include <optional>
#include <string>

#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/server/call_control.hpp"

namespace hefesto::mcp::detail {

class ThrottledProgress final : public ProgressSink {
 public:
  /// `send` writes one notification; `may_send` says whether notifications
  /// may go out now (the client has sent notifications/initialized).
  ThrottledProgress(Json token, Clock& clock, std::chrono::milliseconds interval,
                    std::function<void(const Json&)> send, std::function<bool()> may_send);

  void report(double progress, std::optional<double> total, std::string message) override;
  /// No notification after this returns.
  void close();

 private:
  Json token_;
  Clock& clock_;
  std::chrono::milliseconds interval_;
  std::function<void(const Json&)> send_;
  std::function<bool()> may_send_;
  std::mutex mutex_;
  bool closed_ = false;
  bool sent_any_ = false;
  double last_progress_ = 0.0;
  Clock::time_point last_sent_{};
};

}  // namespace hefesto::mcp::detail
