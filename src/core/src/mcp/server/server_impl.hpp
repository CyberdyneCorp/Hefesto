// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private: the state of one MCP connection (design D6, D7). server.cpp has
// the reader loop, output and logging; server_methods.cpp the method table
// and the queued calls.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/rpc/line_splitter.hpp"
#include "hefesto/mcp/rpc/message.hpp"
#include "hefesto/mcp/server/call_control.hpp"
#include "hefesto/mcp/server/server.hpp"
#include "hefesto/mcp/server/subscriptions.hpp"

namespace hefesto::mcp {

/// Log messages kept while the server waits for `initialize`.
inline constexpr std::size_t kMaxPendingLogs = 1'000;

class Server::Impl {
 public:
  Impl(ServerConfig config, tools::Registry& registry, ResourceProvider& resources, CallQueue& queue,
       AuditSink& audit);

  // --- server.cpp ---
  void run(rpc::Transport& transport);
  void stop();
  void log(const diag::Diagnostic& diagnostic);
  void handle_event(rpc::SplitEvent event);
  void handle_line(std::string_view line);
  void send(const Json& message);
  void send_error(const std::optional<rpc::RequestId>& id, const diag::Diagnostic& error,
                  const Json& extra = nullptr);
  void flush_logs();
  [[nodiscard]] Clock& clock() const;
  [[nodiscard]] bool operating() const noexcept { return state_.load() == State::operating; }

  // --- server_methods.cpp ---
  void dispatch(rpc::Message message);
  void handle_request(const rpc::Message& message);
  void handle_notification(const rpc::Message& message);
  void on_initialize(const rpc::Message& message);
  void on_set_level(const rpc::Message& message);
  void on_tools_list(const rpc::Message& message);
  void on_tools_call(const rpc::Message& message);
  void on_resources(const rpc::Message& message);
  void on_cancelled(const rpc::Message& message);
  void run_tool_call(const rpc::RequestId& id, const Json& params, const std::shared_ptr<CancelSignal>& cancel);
  void run_resource_call(const rpc::Message& message);
  [[nodiscard]] Json resource_read(const rpc::Message& message);
  [[nodiscard]] Json resource_list(const rpc::Message& message);
  [[nodiscard]] Json templates_list(const rpc::Message& message);
  [[nodiscard]] Json resource_subscribe(const rpc::Message& message);
  [[nodiscard]] Json resource_unsubscribe(const rpc::Message& message);

  // --- subscriptions (server.cpp) ---
  void start_notifications();
  void stop_notifications();
  void poll_notifications();
  void run_refresh();
  [[nodiscard]] bool rate_limited();
  void queue_call(const rpc::Message& message, std::function<void(const std::shared_ptr<CancelSignal>&)> body,
                  bool tool_call);
  void finish_call(const std::string& id_key);
  /// True when a queued or running call has the id `id_key`.
  [[nodiscard]] bool in_flight(const std::string& id_key);
  void send_tool_result(const rpc::RequestId& id, const Json& result);

  enum class State : std::uint8_t { awaiting_initialize, initialized_pending, operating };

  ServerConfig config_;
  tools::Registry& registry_;
  ResourceProvider& resources_;
  CallQueue& queue_;
  AuditSink& audit_;
  SessionHost host_;
  std::uint64_t connection_;

  std::mutex write_mutex_;
  rpc::Transport* transport_ = nullptr;
  std::atomic<State> state_{State::awaiting_initialize};
  std::atomic<LogLevel> level_;
  std::atomic<bool> stopping_{false};

  std::mutex calls_mutex_;
  std::set<std::string> in_flight_;          // id keys of queued or running calls
  std::deque<Clock::time_point> call_times_;  // the rate window
  std::vector<diag::Diagnostic> pending_logs_;  // at most kMaxPendingLogs

  // Resource notifications: created by run() (on the host's clock), alive
  // until the server is destroyed; the ticker thread polls the window.
  std::unique_ptr<Subscriptions> subscriptions_;
  std::atomic<bool> refresh_queued_{false};
  bool listening_ = false;  // run()'s thread only
  std::mutex ticker_mutex_;
  std::condition_variable ticker_wake_;
  bool ticker_stop_ = false;
  std::thread ticker_;
};

}  // namespace hefesto::mcp
