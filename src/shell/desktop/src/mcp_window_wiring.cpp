// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The main window's MCP wiring (mcp_window_wiring.hpp). Owner: SHELL.

#include "hefesto/shell/mcp_window_wiring.hpp"

#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "hefesto/app/project_file.hpp"
#include "hefesto/app/settings_layers.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/safety/optin.hpp"
#include "hefesto/mcp/safety/paths.hpp"
#include "hefesto/shell/gui_script.hpp"

namespace hefesto::shell::mcp {

namespace safety = hefesto::mcp::safety;

McpEndpointOptions desktop_endpoint_options(platform::FileSystem& files, const platform::Path& project,
                                            const platform::Path& preferences) {
  McpEndpointOptions options;
  options.project = project;
  app::install_builtin_defaults(options.settings);
  // A missing or unreadable preferences file is no opt-in (MCP-SAFETY-001 at enable).
  static_cast<void>(app::load_preferences(files, preferences, options.settings));
  if (files.exists(project / std::string{app::kProjectFileName})) {
    auto file = app::load_project(files, project);
    if (file.ok()) {
      app::apply_project(options.settings, file.value());
      if (const auto& pin = file.value().pdk) options.pdk_names = {pin->variant, pin->family};
    }
  }
  return options;
}

double internal_units_per_micron(const UnitScale& scale) noexcept {
  if (!scale.microns_per_lambda || *scale.microns_per_lambda <= 0.0 || scale.lambda <= 0) return 1.0;
  return static_cast<double>(scale.internal) / (static_cast<double>(scale.lambda) * *scale.microns_per_lambda);
}

McpWindowWiring::McpWindowWiring(McpWiringHost host)
    : host_(std::move(host)),
      files_(host_.files != nullptr ? *host_.files : local_files_),
      ui_thread_(std::this_thread::get_id()),
      endpoint_(host_.session),
      port_(*this, [this] { return endpoint_options(); }),
      store_(files_, host_.preferences, [this]() -> const app::SettingsStack& {
        settings_ = base().settings;  // the preferences file as it is now
        return settings_;
      }) {
  set_agent_actions(AgentActions{host_.open_sheet, host_.toggle_activity, [this] { return snapshot(); }});
  waker_ = std::thread([this] { wake_loop(); });
}

McpWindowWiring::~McpWindowWiring() {
  set_agent_actions({});
  {
    const std::lock_guard lock{waker_mutex_};
    stop_ = true;
  }
  waker_cv_.notify_all();
  if (waker_.joinable()) waker_.join();
  endpoint_.disable();
}

McpEndpointOptions McpWindowWiring::base() const {
  McpEndpointOptions options =
      host_.base_options ? host_.base_options() : desktop_endpoint_options(files_, host_.project, host_.preferences);
  if (options.project.empty()) options.project = host_.project;
  std::error_code ec;
  platform::Path canonical = std::filesystem::canonical(options.project, ec);
  if (!ec) options.project = std::move(canonical);  // the opt-in's key (as the endpoint reads it)
  return options;
}

// The options of one enable: the session's, with the card, the audit
// annotation, the events and the clock of this window.
McpEndpointOptions McpWindowWiring::endpoint_options() {
  McpEndpointOptions options = base();
  without_asking_.store(safety::load_optin(options.settings, options.project).optin.approve_without_asking);
  options.ask = [this](std::uint64_t connection, const hefesto::mcp::ApprovalRequest& request,
                       std::chrono::seconds timeout) { return ask(connection, request, timeout); };
  options.annotate_audit = [this](std::uint64_t connection, hefesto::mcp::AuditRecord& record) {
    annotate(connection, record);
  };
  options.withdraw_approvals = [this](std::uint64_t connection) {
    approvals_.forget_connection(std::to_string(connection), now());
  };
  options.on_event = [this](const McpEndpointEvent& event) { on_event(event); };
  options.clock = host_.clock;
  return options;
}

double McpWindowWiring::units_per_micron() const {
  const double upm = host_.units_per_micron ? host_.units_per_micron() : 1.0;
  return upm > 0.0 ? upm : 1.0;
}

McpWindowWiring::time_point McpWindowWiring::now() const {
  return host_.clock != nullptr ? host_.clock->now() : hefesto::mcp::steady_clock().now();
}

// --- command loop (design D7) -------------------------------------------------------

std::size_t McpWindowWiring::drain(bool busy) {
  if (in_call_) return 0;  // the outer drain wakes again when it ends (below)
  // A user command runs: nothing drains, and the waker may ask for a frame
  // again, so the queued calls run even if no other frame follows the command.
  wake_posted_.store(false);
  if (busy) return 0;
  const auto until = std::chrono::steady_clock::now() + host_.drain_slice;
  std::size_t ran = 0;
  in_call_ = true;
  while ((ran == 0 || std::chrono::steady_clock::now() < until) && endpoint_.drain_one()) ++ran;
  in_call_ = false;
  if (endpoint_.pending() > 0 && host_.wake && !wake_posted_.exchange(true)) host_.wake();
  return ran;
}

// While the endpoint is off (MCP's default) the waker sleeps until the
// sheet starts it; while it listens, it looks for queued calls every poll.
void McpWindowWiring::wake_loop() {
  std::unique_lock lock{waker_mutex_};
  while (!stop_) {
    waker_cv_.wait(lock, [this] { return stop_ || armed_; });
    if (waker_cv_.wait_for(lock, host_.wake_poll, [this] { return stop_ || !armed_; })) continue;
    lock.unlock();
    poll_queue();
    lock.lock();
  }
}

void McpWindowWiring::poll_queue() {
  waker_polls_.fetch_add(1);
  if (!endpoint_.enabled() || endpoint_.pending() == 0 || !host_.wake) return;
  if (!wake_posted_.exchange(true)) host_.wake();
}

void McpWindowWiring::arm_waker(bool listening) {
  {
    const std::lock_guard lock{waker_mutex_};
    armed_ = listening;
  }
  waker_cv_.notify_all();
}

McpWindowWiring::WakingPort::WakingPort(McpWindowWiring& wiring, EndpointPortAdapter::OptionsFactory options)
    : wiring_(wiring), inner_(wiring.endpoint_, std::move(options)) {}

diag::Status McpWindowWiring::WakingPort::enable(const McpEnableOptions& options) {
  auto status = inner_.enable(options);
  wiring_.arm_waker(wiring_.endpoint_.enabled());  // a refused enable leaves the previous state
  return status;
}

void McpWindowWiring::WakingPort::disable() {
  inner_.disable();
  wiring_.arm_waker(false);
}

// --- state --------------------------------------------------------------------------

McpEndpointSnapshot McpWindowWiring::snapshot() const {
  return port_.snapshot();
}

StatusChip McpWindowWiring::status_chip() const {
  return mcp_status_chip(snapshot(), approvals_.pending());
}

McpSheetInputs McpWindowWiring::sheet_inputs() const {
  const McpEndpointOptions options = base();
  const auto mark = safety::pdk_confidential_mark(options.settings, options.pdk_names);
  return McpSheetInputs{options.project, safety::is_confidential(options.settings, mark.marked), false};
}

ActivityLoad McpWindowWiring::load_activity_records() const {
  return load_activity(files_, host_.project);
}

std::unique_ptr<McpScratchPort> McpWindowWiring::scratch_port(std::string_view connection_id, std::string client) {
  const auto number = connection_number(connection_id);
  if (!number || host_.session.editor == nullptr) return nullptr;
  return std::make_unique<ScratchPortAdapter>(endpoint_, *host_.session.editor, *number, std::move(client));
}

void McpWindowWiring::on_event(const McpEndpointEvent& event) {
  if (event.kind == McpEndpointEvent::Kind::disconnected) forget(event.connection);
  generation_.fetch_add(1);
  if (host_.wake && !wake_posted_.exchange(true)) host_.wake();  // the sheet and the chip redraw
}

void McpWindowWiring::forget(std::uint64_t connection) {
  approvals_.forget_connection(std::to_string(connection), now());
  const std::lock_guard lock{mutex_};
  approvers_.erase(connection);
}

// --- the card and the audit records ---------------------------------------------------

std::shared_ptr<McpConnectionApprover> McpWindowWiring::approver_for(std::uint64_t connection) {
  const std::lock_guard lock{mutex_};
  auto& slot = approvers_[connection];
  if (!slot) {
    const hefesto::mcp::Clock& clock = host_.clock != nullptr ? *host_.clock : hefesto::mcp::steady_clock();
    slot = std::make_shared<McpConnectionApprover>(approvals_, clock, std::to_string(connection),
                                                   [this] { pump_or_wait(); });
  }
  return slot;
}

// The UI thread draws a frame (the card is drawn and takes its clicks)
// with the layout's input blocked, as for a running script's Interrupt
// card, so no user command starts inside the agent's call (Q-AGENT-74);
// another thread only waits a slice (the model's answer ends the wait).
void McpWindowWiring::pump_or_wait() const {
  if (std::this_thread::get_id() == ui_thread_ && host_.pump) {
    const ScriptInputBlock no_input;
    host_.pump();
    return;
  }
  std::this_thread::sleep_for(std::chrono::milliseconds{1});
}

hefesto::mcp::Decision McpWindowWiring::ask(std::uint64_t connection, const hefesto::mcp::ApprovalRequest& request,
                                            std::chrono::seconds timeout) {
  const std::shared_ptr<McpConnectionApprover> approver = approver_for(connection);  // kept while it waits
  if (host_.wake) host_.wake();  // the chip and the card show at once
  return approver->ask(request, timeout);
}

void McpWindowWiring::annotate(std::uint64_t connection, hefesto::mcp::AuditRecord& record) {
  if (record.kind != "tool") return;
  std::optional<ApprovalLabel> label;
  {
    const std::lock_guard lock{mutex_};
    if (const auto it = approvers_.find(connection); it != approvers_.end()) label = it->second->take_last();
  }
  if (!label && record.tool_class != "read" && without_asking_.load()) label = ApprovalLabel::without_asking;
  annotate_approval(record, label);
  if (record.outcome == "ok" && record.tool_class == "edit") {
    highlight_.add(touched_regions(record.arguments, units_per_micron()), now());
  }
}

}  // namespace hefesto::shell::mcp
