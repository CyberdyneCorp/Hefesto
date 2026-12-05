// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// ThrottledProgress (design D7, Q-AGENT-22).
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include "mcp/server/progress.hpp"

#include <cmath>
#include <utility>

#include "hefesto/mcp/rpc/message.hpp"

namespace hefesto::mcp::detail {

ThrottledProgress::ThrottledProgress(Json token, Clock& clock, std::chrono::milliseconds interval,
                                     std::function<void(const Json&)> send, std::function<bool()> may_send)
    : token_(std::move(token)),
      clock_(clock),
      interval_(interval),
      send_(std::move(send)),
      may_send_(std::move(may_send)) {}

void ThrottledProgress::report(double progress, std::optional<double> total, std::string message) {
  const std::lock_guard lock{mutex_};
  if (closed_ || !may_send_() || !std::isfinite(progress)) {
    return;
  }
  const Clock::time_point now = clock_.now();
  if (sent_any_ && now - last_sent_ < interval_) {
    return;
  }
  // Strictly increasing (design D7): one more than the last value when a
  // report does not advance.
  const double value = sent_any_ && progress <= last_progress_ ? last_progress_ + 1.0 : progress;
  Json params = Json::object();
  params["progressToken"] = token_;
  params["progress"] = value;
  if (total && std::isfinite(*total)) {
    params["total"] = *total;
  }
  if (!message.empty()) {
    params["message"] = std::move(message);
  }
  send_(rpc::make_notification("notifications/progress", std::move(params)));
  sent_any_ = true;
  last_progress_ = value;
  last_sent_ = now;
}

void ThrottledProgress::close() {
  const std::lock_guard lock{mutex_};
  closed_ = true;
}

}  // namespace hefesto::mcp::detail
