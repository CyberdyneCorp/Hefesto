// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The main window's MCP wiring (openspec/changes/m11-agent-mcp-server tasks
// 17.2-17.4, round 3; design D7, D12, D14, D19; capability agent-mcp-server
// "Desktop endpoint", "Desktop approval and activity", "Scratch-session
// isolation"; Q-AGENT-19, -31, -65, -66, -67, -68). It owns the desktop
// session's McpEndpoint and connects it to the screens' view models:
//   - the endpoint port (EndpointPortAdapter) and the opt-in store
//     (SettingsOptInStore over the user's preferences file) the MCP Server
//     sheet applies through;
//   - the approval card: one McpConnectionApprover per connection over the
//     shared McpApprovalModel (the endpoint's `ask` hook), pumping frames
//     while it waits on the UI thread; a closing connection's card is
//     withdrawn;
//   - the audit records (the endpoint's `annotate_audit` hook): the
//     approval answer of each tool call ("without asking", "not asked",
//     ...) for the MCP Activity panel, and the regions a successful edit
//     touched for the canvas highlight (2 s; one bounding box above 256
//     regions, Q-AGENT-67);
//   - the command loop (design D7): drain() runs queued agent calls on the
//     UI thread between user commands, never while one runs (or inside a
//     call), for at most a short slice per frame; a waker thread asks the
//     UI thread for a frame while calls are queued. The waker polls only
//     while the endpoint listens (started through port()); while MCP is
//     off (the default) it sleeps on a condition variable;
//   - the Agent menu's actions (set_agent_actions) and the status chip.
//
// Toolkit-free (no Raven): the Raven screens (mcp_screens.hpp) and the
// main window (mcp_window.cpp) use it; tested headless in
// tests/unit/mcp/shell/. Owner: SHELL.

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/mcp/server/approver.hpp"
#include "hefesto/mcp/server/audit_sink.hpp"
#include "hefesto/mcp/server/call_control.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/shell/mcp_activity_model.hpp"
#include "hefesto/shell/mcp_agent_menu.hpp"
#include "hefesto/shell/mcp_approval_model.hpp"
#include "hefesto/shell/mcp_desktop_approver.hpp"
#include "hefesto/shell/mcp_endpoint.hpp"
#include "hefesto/shell/mcp_endpoint_adapter.hpp"
#include "hefesto/shell/mcp_highlight.hpp"
#include "hefesto/shell/mcp_ports.hpp"
#include "hefesto/shell/mcp_sheet_model.hpp"
#include "hefesto/shell/view_models.hpp"

namespace hefesto::shell::mcp {

/// At most this long of agent calls per drain() (at least one call runs),
/// so a burst of calls keeps the frame time (design D20).
inline constexpr std::chrono::milliseconds kDrainSlice{4};
/// How often the waker looks for queued calls while the endpoint listens
/// (it does not poll while the endpoint is off).
inline constexpr std::chrono::milliseconds kWakePoll{2};

/// What the wiring needs from the window.
struct McpWiringHost {
  McpSessionPorts session;   // the desktop session (dispatcher, editor, ...)
  platform::Path project;    // the project folder
  platform::Path preferences;  // the user's preferences file (the opt-in)
  /// The preferences file, the project file and the audit files (null: the local disk).
  platform::FileSystem* files = nullptr;
  /// The endpoint options of the session (settings, PDK names); null:
  /// desktop_endpoint_options(files, project, preferences). Called at each
  /// enable, so the opt-in the sheet just saved is read again.
  std::function<McpEndpointOptions()> base_options;
  /// Draws one frame while an approval card waits on the UI thread.
  std::function<void()> pump;
  /// Any thread: asks the UI thread to call drain() soon (a posted task).
  std::function<void()> wake;
  /// Internal units per µm of the technology, for the highlight (null: 1).
  std::function<double()> units_per_micron;
  /// The window's actions of the Agent menu.
  std::function<void()> open_sheet;
  std::function<void()> toggle_activity;
  hefesto::mcp::Clock* clock = nullptr;  // null: the steady clock
  std::chrono::milliseconds wake_poll = kWakePoll;
  std::chrono::milliseconds drain_slice = kDrainSlice;
};

/// The endpoint options of a desktop session in `project`: the settings
/// stack (built-in defaults, the user's preferences, the project's
/// hefesto.project) and the PDK names it pins (variant, family).
[[nodiscard]] McpEndpointOptions desktop_endpoint_options(platform::FileSystem& files, const platform::Path& project,
                                                          const platform::Path& preferences);

/// Internal units per µm from the status bar's unit scale (1 without a
/// CIF output scale).
[[nodiscard]] double internal_units_per_micron(const UnitScale& scale) noexcept;

class McpWindowWiring {
 public:
  using time_point = hefesto::mcp::Clock::time_point;

  /// The calling thread is the UI thread (pumps frames while a card waits).
  explicit McpWindowWiring(McpWiringHost host);
  /// Clears the Agent menu's actions, stops the endpoint and the waker.
  ~McpWindowWiring();
  McpWindowWiring(const McpWindowWiring&) = delete;
  McpWindowWiring& operator=(const McpWindowWiring&) = delete;

  /// The command loop (design D7): runs queued agent calls on the UI
  /// thread for at most the drain slice. Nothing while `busy` (a user
  /// command or a script runs) or inside an agent call (a frame pumped by
  /// the approval card). The number of calls run.
  std::size_t drain(bool busy);
  [[nodiscard]] bool in_call() const noexcept { return in_call_; }
  /// How many times the waker looked for queued calls (tests: none while
  /// the endpoint is off).
  [[nodiscard]] std::uint64_t waker_polls() const noexcept { return waker_polls_.load(); }

  [[nodiscard]] McpEndpointSnapshot snapshot() const;
  /// The status-bar chip: off, listening, n clients, waiting for approval.
  [[nodiscard]] StatusChip status_chip() const;
  /// Bumped on every endpoint event and Apply (screens refresh on a change).
  [[nodiscard]] std::uint64_t generation() const noexcept { return generation_.load(); }
  /// The screens changed the endpoint (Apply, Disconnect): bumps the generation.
  void touch() noexcept { generation_.fetch_add(1); }
  [[nodiscard]] time_point now() const;

  [[nodiscard]] McpEndpoint& endpoint() noexcept { return endpoint_; }
  /// The MCP Server sheet's port: the endpoint's, and it starts and stops the waker.
  [[nodiscard]] McpEndpointPort& port() noexcept { return port_; }
  [[nodiscard]] McpOptInStore& store() noexcept { return store_; }
  [[nodiscard]] McpApprovalModel& approvals() noexcept { return approvals_; }
  [[nodiscard]] McpHighlight& highlight() noexcept { return highlight_; }
  [[nodiscard]] const platform::Path& project() const noexcept { return host_.project; }
  /// Internal units per µm of the session's technology (1 when unknown).
  [[nodiscard]] double units_per_micron() const;

  /// The MCP Server sheet's inputs for this session (the confidential state).
  [[nodiscard]] McpSheetInputs sheet_inputs() const;
  /// The audit files of the project under the Q-AGENT-68 limits.
  [[nodiscard]] ActivityLoad load_activity_records() const;
  /// The scratch review's port for one client of the snapshot; null when
  /// the id is not a connection.
  [[nodiscard]] std::unique_ptr<McpScratchPort> scratch_port(std::string_view connection_id, std::string client);

  /// The endpoint's hooks (public for the tests): the card of `connection`,
  /// and the annotation of its audit records.
  [[nodiscard]] hefesto::mcp::Decision ask(std::uint64_t connection, const hefesto::mcp::ApprovalRequest& request,
                                           std::chrono::seconds timeout);
  void annotate(std::uint64_t connection, hefesto::mcp::AuditRecord& record);

 private:
  /// The endpoint's port; the waker polls while the endpoint listens.
  class WakingPort final : public McpEndpointPort {
   public:
    WakingPort(McpWindowWiring& wiring, EndpointPortAdapter::OptionsFactory options);
    [[nodiscard]] diag::Status enable(const McpEnableOptions& options) override;
    void disable() override;
    [[nodiscard]] McpEndpointSnapshot snapshot() const override { return inner_.snapshot(); }
    void disconnect(std::string_view connection_id) override { inner_.disconnect(connection_id); }

   private:
    McpWindowWiring& wiring_;
    EndpointPortAdapter inner_;
  };

  [[nodiscard]] McpEndpointOptions base() const;
  [[nodiscard]] McpEndpointOptions endpoint_options();
  [[nodiscard]] std::shared_ptr<McpConnectionApprover> approver_for(std::uint64_t connection);
  void on_event(const McpEndpointEvent& event);
  void forget(std::uint64_t connection);
  void pump_or_wait() const;
  void wake_loop();
  void poll_queue();
  void arm_waker(bool listening);

  McpWiringHost host_;
  platform::LocalFileSystem local_files_;
  platform::FileSystem& files_;
  std::thread::id ui_thread_;
  McpEndpoint endpoint_;
  WakingPort port_;
  app::SettingsStack settings_;  // what the opt-in store reads (refreshed at each load)
  SettingsOptInStore store_;
  McpApprovalModel approvals_;
  McpHighlight highlight_;
  mutable std::mutex mutex_;  // approvers_
  std::map<std::uint64_t, std::shared_ptr<McpConnectionApprover>> approvers_;
  std::atomic<bool> without_asking_{false};
  std::atomic<std::uint64_t> generation_{0};
  std::atomic<bool> wake_posted_{false};
  std::atomic<std::uint64_t> waker_polls_{0};
  std::mutex waker_mutex_;  // armed_, stop_
  std::condition_variable waker_cv_;
  bool armed_ = false;  // the endpoint listens: the waker polls
  bool stop_ = false;
  bool in_call_ = false;
  std::thread waker_;
};

}  // namespace hefesto::shell::mcp
