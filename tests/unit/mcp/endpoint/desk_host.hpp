// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The headless desktop test host of the ENDPOINT tests and the MCP-DESK
// goldens (m11-agent-mcp-server tasks 11.2, 11.3, 14.6): a DeskSession with
// a McpEndpoint, a fake UI loop (a thread draining the endpoint's call queue
// between "user commands"), a fake approver whose 120 s timeout follows a
// fake clock, a temporary socket directory, and a socket client.
// Owner: ENDPOINT (openspec/changes/m11-agent-mcp-server design D3).

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include "endpoint/desk_session.hpp"
#include "hefesto/app/settings_layers.hpp"
#include "hefesto/mcp/safety/optin.hpp"
#include "hefesto/mcp/server/approver.hpp"
#include "hefesto/mcp/server/call_control.hpp"
#include "hefesto/script/tcl/tcl_interpreter.hpp"
#include "hefesto/platform_posix/local_socket.hpp"
#include "hefesto/shell/mcp_endpoint.hpp"

namespace hefesto::mcp::test {

using JsonValue = nlohmann::json;

/// A temporary directory under the system's (short enough for sun_path).
class TempDir {
 public:
  TempDir() {
    std::random_device rd;
    path_ = std::filesystem::temp_directory_path() / ("hmcp-" + std::to_string(rd() % 100000000U));
    std::filesystem::create_directories(path_);
    path_ = std::filesystem::canonical(path_);
  }
  ~TempDir() {
    std::error_code ec;
    std::filesystem::remove_all(path_, ec);
  }
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;
  [[nodiscard]] const std::filesystem::path& path() const { return path_; }

 private:
  std::filesystem::path path_;
};

/// The approval card as the tests play it: it records each request and
/// waits until the test answers, the fake clock passes the timeout, or the
/// endpoint withdraws the connection's card.
class FakeApprover final : public Approver {
 public:
  explicit FakeApprover(FakeClock& clock) : clock_(clock) {}

  [[nodiscard]] Decision ask(const ApprovalRequest& request, std::chrono::seconds timeout) override {
    std::unique_lock lock{mutex_};
    asked_.push_back(request);
    asking_ = true;
    changed_.notify_all();
    const auto deadline = clock_.now() + timeout;
    while (!answer_ && !withdrawn_ && clock_.now() < deadline) {
      changed_.wait_for(lock, std::chrono::milliseconds{2});
    }
    asking_ = false;
    if (withdrawn_) {
      withdrawn_ = false;
      return Decision::deny;
    }
    if (!answer_) {
      return Decision::timeout;
    }
    const Decision d = *answer_;
    answer_.reset();
    return d;
  }

  /// Waits until `count` requests were asked (false after 10 s).
  bool wait_asked(std::size_t count) {
    std::unique_lock lock{mutex_};
    return changed_.wait_for(lock, std::chrono::seconds{10}, [&] { return asked_.size() >= count; });
  }
  void answer(Decision d) {
    const std::lock_guard lock{mutex_};
    answer_ = d;
    changed_.notify_all();
  }
  /// The endpoint closes a connection: an open card closes (denied).
  void withdraw() {
    const std::lock_guard lock{mutex_};
    withdrawn_ = asking_;
    changed_.notify_all();
  }
  [[nodiscard]] std::vector<ApprovalRequest> asked() const {
    const std::lock_guard lock{mutex_};
    return {asked_.begin(), asked_.end()};
  }

 private:
  FakeClock& clock_;
  mutable std::mutex mutex_;
  std::condition_variable changed_;
  std::deque<ApprovalRequest> asked_;
  std::optional<Decision> answer_;
  bool asking_ = false;
  bool withdrawn_ = false;
};

/// One MCP client on the endpoint's socket.
class SocketClient {
 public:
  /// Connects and sends `token` (nullopt: send nothing).
  SocketClient(const std::filesystem::path& socket, const std::optional<std::string>& token) {
    auto fd = platform_posix::connect_local(socket);
    REQUIRE(fd.ok());
    fd_ = fd.value();
    if (token) {
      send_raw(platform_posix::token_line(*token));
    }
  }
  ~SocketClient() {
    if (fd_ >= 0) {
      ::close(fd_);
    }
  }
  SocketClient(const SocketClient&) = delete;
  SocketClient& operator=(const SocketClient&) = delete;

  void send_raw(std::string_view bytes) const {
    while (!bytes.empty()) {
#if defined(MSG_NOSIGNAL)
      constexpr int flags = MSG_NOSIGNAL;  // a peer that closed must not kill the test (Linux)
#else
      constexpr int flags = 0;  // connect_local set SO_NOSIGPIPE
#endif
      const ssize_t n = ::send(fd_, bytes.data(), bytes.size(), flags);
      if (n <= 0) {
        return;
      }
      bytes.remove_prefix(static_cast<std::size_t>(n));
    }
  }
  void send(const JsonValue& message) const { send_raw(message.dump() + "\n"); }

  /// The next message, or nullopt after `timeout` or at the end of input.
  std::optional<JsonValue> next(std::chrono::milliseconds timeout = std::chrono::seconds{10}) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (true) {
      if (const auto newline = buffer_.find('\n'); newline != std::string::npos) {
        const std::string line = buffer_.substr(0, newline);
        buffer_.erase(0, newline + 1);
        return JsonValue::parse(line);
      }
      if (closed_ || !fill(deadline)) {
        return std::nullopt;
      }
    }
  }
  /// The response to `id`, skipping notifications.
  std::optional<JsonValue> response(const JsonValue& id, std::chrono::milliseconds timeout = std::chrono::seconds{10}) {
    while (auto m = next(timeout)) {
      if (m->contains("id") && (*m)["id"] == id) {
        return m;
      }
    }
    return std::nullopt;
  }
  /// True when the endpoint closed the connection within `timeout`.
  bool closed_by_peer(std::chrono::milliseconds timeout = std::chrono::seconds{10}) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!closed_ && fill(deadline)) {
    }
    return closed_;
  }
  [[nodiscard]] const std::string& pending_bytes() const { return buffer_; }

  void initialize(std::string_view name = "claude-code") {
    send({{"jsonrpc", "2.0"},
          {"id", 0},
          {"method", "initialize"},
          {"params",
           {{"protocolVersion", "2025-06-18"}, {"capabilities", JsonValue::object()}, {"clientInfo", {{"name", name}, {"version", "1"}}}}}});
    auto r = response(0);
    REQUIRE(r);
    REQUIRE(r->contains("result"));
    send({{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}});
  }
  /// tools/call `name` with `arguments`; the response.
  std::optional<JsonValue> call(int id, std::string_view name, JsonValue arguments,
                                std::chrono::milliseconds timeout = std::chrono::seconds{10}) {
    send({{"jsonrpc", "2.0"}, {"id", id}, {"method", "tools/call"}, {"params", {{"name", name}, {"arguments", std::move(arguments)}}}});
    return response(id, timeout);
  }

 private:
  bool fill(std::chrono::steady_clock::time_point deadline) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
    if (left.count() <= 0) {
      return false;
    }
    pollfd pfd{fd_, POLLIN, 0};
    if (::poll(&pfd, 1, static_cast<int>(left.count())) <= 0) {
      return false;
    }
    char chunk[4096];
    const ssize_t n = ::read(fd_, chunk, sizeof chunk);
    if (n <= 0) {
      closed_ = true;
      return false;
    }
    buffer_.append(chunk, static_cast<std::size_t>(n));
    return true;
  }

  int fd_ = -1;
  std::string buffer_;
  bool closed_ = false;
};

/// The opt-in of `project` in the user layer of `settings`.
inline void opt_in(app::SettingsStack& settings, const std::filesystem::path& project, std::set<tools::ToolClass> classes,
                   bool approve_without_asking = false) {
  safety::OptIn o;
  o.enabled = true;
  o.classes = std::move(classes);
  o.approve_without_asking = approve_without_asking;
  settings.set(app::SettingLayer::user, app::kMcpOptins, safety::with_optin("", project.generic_string(), o));
}

/// The headless desktop test host.
/// Runs Tcl's process-wide initialization once, through an interpreter made
/// and dropped on the calling thread. tcl_result_text() starts Tcl without
/// it, and release_thread_tcl_state() frees a thread's Tcl data only after
/// it, so without this the fake UI loop's tool calls leaked (LSan).
inline void initialize_tcl_process(editor::EditorState& editor) {
  static std::once_flag once;
  std::call_once(once, [&editor] { static_cast<void>(script::create_project_interpreter(editor, {})); });
}

class DeskHost {
 public:
  DeskHost() : approver_(clock_) {
    initialize_tcl_process(session_.editor());
    app::install_builtin_defaults(options_.settings);
    options_.project = "/work";
    options_.socket_dir = dir_.path() / "sock";
    options_.approver = &approver_;
    options_.withdraw_approvals = [this](std::uint64_t) { approver_.withdraw(); };
    options_.clock = &clock_;
    options_.audit_files = &session_.files();
    options_.on_event = [this](const shell::McpEndpointEvent& e) {
      const std::lock_guard lock{events_mutex_};
      events_.push_back(e);
    };
  }
  ~DeskHost() {
    stop_loop();
    endpoint_.reset();
  }
  DeskHost(const DeskHost&) = delete;
  DeskHost& operator=(const DeskHost&) = delete;

  /// Enables the endpoint (the opt-in granted with `classes`) and starts the
  /// fake UI loop.
  void enable(std::set<tools::ToolClass> classes = {tools::ToolClass::read, tools::ToolClass::edit},
              bool approve_without_asking = false, bool scratch = false) {
    opt_in(options_.settings, options_.project, std::move(classes), approve_without_asking);
    options_.scratch = scratch;
    auto status = endpoint().enable(options_);
    if (!status.ok()) {
      UNSCOPED_INFO(status.error().code << ": " << status.error().text);
    }
    REQUIRE(status.ok());
    start_loop();
  }

  shell::McpEndpoint& endpoint() {
    if (!endpoint_) {
      endpoint_ = std::make_unique<shell::McpEndpoint>(ports());
    }
    return *endpoint_;
  }
  shell::McpSessionPorts ports() {
    shell::McpSessionPorts p;
    p.dispatcher = &session_.dispatcher();
    p.editor = &session_.editor();
    p.commands = &session_.commands();
    p.services.emplace(session_.services());
    p.project = session_.project();
    p.tool_files = &session_.files();
    p.prepare_scratch = [this](editor::EditorState& e) { session_.prepare(e); };
    return p;
  }

  /// The fake UI loop: drains one agent call at a time, as the shell's
  /// command loop does between user commands.
  void start_loop() {
    if (loop_.joinable()) {
      return;
    }
    stop_.store(false);
    loop_ = std::thread([this] {
      while (!stop_.load()) {
        if (paused_.load() || !endpoint_->drain_one()) {
          std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
      }
      script::release_thread_tcl_state();  // the tool calls made Tcl objects on this thread
    });
  }
  void stop_loop() {
    stop_.store(true);
    if (loop_.joinable()) {
      loop_.join();
    }
  }
  /// While paused, queued calls wait (a user command runs).
  void pause(bool on) { paused_.store(on); }

  [[nodiscard]] std::string token() const {
    const auto descriptors = platform_posix::list_descriptors(options_.socket_dir);
    REQUIRE(descriptors.size() == 1);
    return descriptors.front().token;
  }
  [[nodiscard]] std::filesystem::path socket() { return endpoint().state().socket; }
  std::unique_ptr<SocketClient> client(std::string_view name = "claude-code") {
    auto c = std::make_unique<SocketClient>(socket(), token());
    c->initialize(name);
    return c;
  }

  [[nodiscard]] std::vector<shell::McpEndpointEvent> events() const {
    const std::lock_guard lock{events_mutex_};
    return events_;
  }
  /// Waits until an event of `kind` was seen (false after 10 s).
  bool wait_event(shell::McpEndpointEvent::Kind kind) const {
    for (int i = 0; i < 2000; ++i) {
      for (const auto& e : events()) {
        if (e.kind == kind) {
          return true;
        }
      }
      std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    return false;
  }
  /// Waits until the endpoint lists `count` clients.
  bool wait_clients(std::size_t count) {
    for (int i = 0; i < 2000; ++i) {
      if (endpoint().state().clients.size() == count) {
        return true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    return false;
  }

  DeskSession& session() { return session_; }
  FakeClock& clock() { return clock_; }
  FakeApprover& approver() { return approver_; }
  shell::McpEndpointOptions& options() { return options_; }
  [[nodiscard]] const TempDir& dir() const { return dir_; }

 private:
  TempDir dir_;
  DeskSession session_;
  FakeClock clock_;
  FakeApprover approver_;
  shell::McpEndpointOptions options_;
  std::unique_ptr<shell::McpEndpoint> endpoint_;
  std::thread loop_;
  std::atomic<bool> stop_{false};
  std::atomic<bool> paused_{false};
  mutable std::mutex events_mutex_;
  std::vector<shell::McpEndpointEvent> events_;
};

/// The diagnostic codes of a tools/call result.
inline std::vector<std::string> result_codes(const JsonValue& response) {
  std::vector<std::string> codes;
  const auto& result = response.at("result");
  if (result.contains("structuredContent") && result["structuredContent"].contains("diagnostics")) {
    for (const auto& d : result["structuredContent"]["diagnostics"]) {
      codes.push_back(d.value("code", ""));
    }
  }
  return codes;
}

inline bool has_code(const JsonValue& response, std::string_view code) {
  const auto codes = result_codes(response);
  return std::find(codes.begin(), codes.end(), code) != codes.end() ||
         response.dump().find(std::string{code}) != std::string::npos;
}

}  // namespace hefesto::mcp::test
